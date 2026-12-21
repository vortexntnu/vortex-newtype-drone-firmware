#include "gripper_controller/lib/gripper_controller.hpp"

#include <algorithm>
#include <cmath>

#include "gripper_controller/lib/gripper_controller_utils.hpp"

namespace vortex::control {

namespace {

bool timed_out(const ServoFeedback &servo, uint32_t now_ms,
               uint32_t timeout_ms) {
  return !servo.received || now_ms - servo.last_update_ms > timeout_ms;
}

/** Measured torque may sit just below the limit, so 90 % counts as reached. */
bool at_torque_limit(uint16_t torque, uint16_t limit) {
  return static_cast<uint32_t>(torque) * 10u >=
         static_cast<uint32_t>(limit) * 9u;
}

} // namespace

GripperController::GripperController(const GripperParams &params)
    : params_(params), rotate_filter_(params.rotate_filter),
      pinch_filter_(params.pinch_filter) {}

void GripperController::set_command(const GripperCommand &command) {
  if (!std::isfinite(command.rotate) || !std::isfinite(command.pinch) ||
      !std::isfinite(command.convergence_threshold)) {
    return;
  }

  const GripperCommand previous = command_;
  command_ = command;
  command_.rotate =
      std::clamp(command.rotate, params_.rotate_min, params_.rotate_max);
  command_.pinch =
      std::clamp(command.pinch, params_.pinch_min, params_.pinch_max);

  // An axis that is not part of the mode keeps its last target.
  if (!moves_rotate()) {
    command_.rotate = previous.rotate;
  }
  if (!moves_pinch()) {
    command_.pinch = previous.pinch;
  }

  const bool changed = !has_command_ || command_.rotate != previous.rotate ||
                       command_.pinch != previous.pinch ||
                       command_.mode != previous.mode;
  if (changed) {
    has_command_ = true;
    new_command_ = true;
    pinch_gripping_ = false;
    status_.faults &= static_cast<uint8_t>(~fault_rotate_stall);
  }
}

GripperOutputs GripperController::step(const GripperInputs &inputs) {
  update_measurements(inputs);
  update_timeouts(inputs);

  // Without a position from both servos we do not know where the gripper is.
  if (!inputs.rotate.received || !inputs.pinch.received) {
    status_.state = GripperState::fault;
    return GripperOutputs{};
  }

  if (!filters_started_) {
    start_filters();
  }

  update_stalls(inputs);

  const bool was_fault = status_.state == GripperState::fault;
  update_state();
  const bool is_fault = status_.state == GripperState::fault;

  // Entering a fault: stop where we are.
  // Leaving a fault: continue from where we are, without a jump.
  if (was_fault != is_fault) {
    rotate_filter_.reset(status_.rotate);
    pinch_filter_.reset(status_.pinch);
  }

  if (!is_fault) {
    rotate_filter_.step(command_.rotate, params_.time_step_s);
    pinch_filter_.step(command_.pinch, params_.time_step_s);
  }

  return make_outputs();
}

const GripperStatus &GripperController::status() const { return status_; }

bool GripperController::moves_rotate() const {
  return command_.mode != GripperMode::only_pinch;
}

bool GripperController::moves_pinch() const {
  return command_.mode != GripperMode::only_rotate;
}

void GripperController::update_measurements(const GripperInputs &inputs) {
  if (inputs.rotate.received) {
    status_.rotate = counts_to_radians(inputs.rotate.position_counts,
                                       params_.rotate_zero_counts);
  }
  if (inputs.pinch.received) {
    status_.pinch = counts_to_radians(inputs.pinch.position_counts,
                                      params_.pinch_zero_counts);
  }
}

void GripperController::update_timeouts(const GripperInputs &inputs) {
  // Timeout faults clear by themselves when the servo answers again.
  status_.faults &=
      static_cast<uint8_t>(~(fault_rotate_timeout | fault_pinch_timeout));

  if (timed_out(inputs.rotate, inputs.now_ms, params_.servo_timeout_ms)) {
    status_.faults |= fault_rotate_timeout;
  }
  if (timed_out(inputs.pinch, inputs.now_ms, params_.servo_timeout_ms)) {
    status_.faults |= fault_pinch_timeout;
  }
}

void GripperController::start_filters() {
  rotate_filter_.reset(status_.rotate);
  pinch_filter_.reset(status_.pinch);

  // An axis nobody has commanded yet stays where it is.
  if (!has_command_ || !moves_rotate()) {
    command_.rotate = status_.rotate;
  }
  if (!has_command_ || !moves_pinch()) {
    command_.pinch = status_.pinch;
  }

  new_command_ = true; // Starts the stall timers
  filters_started_ = true;
}

void GripperController::update_stalls(const GripperInputs &inputs) {
  const float threshold = command_.convergence_threshold;
  rotate_arrived_ = std::fabs(command_.rotate - status_.rotate) < threshold;
  pinch_arrived_ = std::fabs(command_.pinch - status_.pinch) < threshold;

  // Stalled: pushing as hard as allowed without having arrived.
  const bool can_stall =
      has_command_ && !new_command_ && status_.faults == 0;
  const bool rotate_stalled =
      can_stall && moves_rotate() && !rotate_arrived_ &&
      at_torque_limit(inputs.rotate.torque, params_.moving_torque_limit);
  const bool pinch_stalled =
      can_stall && moves_pinch() && !pinch_arrived_ &&
      at_torque_limit(inputs.pinch.torque, params_.moving_torque_limit);
  new_command_ = false;

  if (!rotate_stalled) {
    rotate_free_ms_ = inputs.now_ms;
  }
  if (!pinch_stalled) {
    pinch_free_ms_ = inputs.now_ms;
  }

  // A blocked rotation is a fault. A blocked pinch means we hold an object.
  if (rotate_stalled &&
      inputs.now_ms - rotate_free_ms_ >= params_.stall_time_ms) {
    status_.faults |= fault_rotate_stall;
  }
  if (pinch_stalled &&
      inputs.now_ms - pinch_free_ms_ >= params_.stall_time_ms) {
    pinch_gripping_ = true;
  }
}

void GripperController::update_state() {
  const bool rotate_done = !moves_rotate() || rotate_arrived_;
  const bool pinch_done = !moves_pinch() || pinch_arrived_ || pinch_gripping_;

  if (status_.faults != 0) {
    status_.state = GripperState::fault;
  } else if (!has_command_) {
    status_.state = GripperState::idle;
  } else if (rotate_done && pinch_done) {
    status_.state = GripperState::holding;
  } else {
    status_.state = GripperState::moving;
  }
}

GripperOutputs GripperController::make_outputs() const {
  // Only an axis that is on its way gets the higher torque limit.
  const bool moving = status_.state == GripperState::moving;
  const bool rotate_moving = moving && moves_rotate() && !rotate_arrived_;
  const bool pinch_moving =
      moving && moves_pinch() && !pinch_arrived_ && !pinch_gripping_;

  GripperOutputs outputs;
  outputs.rotate_target_counts = radians_to_counts(
      rotate_filter_.state().position, params_.rotate_zero_counts);
  outputs.pinch_target_counts = radians_to_counts(
      pinch_filter_.state().position, params_.pinch_zero_counts);
  outputs.rotate_torque_limit = rotate_moving ? params_.moving_torque_limit
                                              : params_.holding_torque_limit;
  outputs.pinch_torque_limit = pinch_moving ? params_.moving_torque_limit
                                            : params_.holding_torque_limit;
  return outputs;
}

} // namespace vortex::control
