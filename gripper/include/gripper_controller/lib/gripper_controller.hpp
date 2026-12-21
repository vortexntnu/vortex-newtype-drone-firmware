#ifndef GRIPPER_CONTROLLER__LIB__GRIPPER_CONTROLLER_HPP_
#define GRIPPER_CONTROLLER__LIB__GRIPPER_CONTROLLER_HPP_

#include <cstdint>

#include "gripper_controller/lib/reference_filter.hpp"

namespace vortex::control {

/** @brief Which axes a command moves. */
enum class GripperMode : uint8_t {
  rotate_and_pinch,
  only_rotate,
  only_pinch,
};

/** @brief What the gripper is doing right now. */
enum class GripperState : uint8_t {
  idle,    // No command received yet
  moving,  // On the way to the target
  holding, // Arrived, or gripping an object
  fault,   // See GripperStatus::faults
};

/** @brief Fault bits, combined in GripperStatus::faults. */
inline constexpr uint8_t fault_rotate_stall = 1u << 0;
inline constexpr uint8_t fault_rotate_timeout = 1u << 1;
inline constexpr uint8_t fault_pinch_timeout = 1u << 2;

/** @brief What the drone asks the gripper to do. */
struct GripperCommand {
  float rotate{}; // [rad]
  float pinch{};  // [rad]
  GripperMode mode{GripperMode::rotate_and_pinch};
  float convergence_threshold{}; // [rad] How close counts as arrived
};

/** @brief Latest measurements from one servo. */
struct ServoFeedback {
  uint16_t position_counts{};
  uint16_t torque{};         // Magnitude, same unit as the torque limits
  uint32_t last_update_ms{}; // When received, never later than now_ms
  bool received{false};      // True once the servo has sent its first message
};

/** @brief What the gripper reports back to the drone. */
struct GripperStatus {
  GripperState state{GripperState::idle};
  float rotate{};   // [rad] Measured
  float pinch{};    // [rad] Measured
  uint8_t faults{}; // Fault bits, 0 means no faults
};

/** @brief Settings for the controller. */
struct GripperParams {
  ReferenceFilterParams rotate_filter;
  ReferenceFilterParams pinch_filter;

  float rotate_min{}; // [rad]
  float rotate_max{}; // [rad]
  float pinch_min{};  // [rad]
  float pinch_max{};  // [rad]

  uint16_t rotate_zero_counts{}; // Servo counts at 0 rad
  uint16_t pinch_zero_counts{};  // Servo counts at 0 rad

  uint16_t moving_torque_limit{};
  uint16_t holding_torque_limit{};

  float time_step_s{}; // Time between calls to step()

  uint32_t stall_time_ms{};
  uint32_t servo_timeout_ms{};
};

/** @brief Everything the controller reads each step. */
struct GripperInputs {
  ServoFeedback rotate;
  ServoFeedback pinch;
  uint32_t now_ms{}; // Current time, same clock as last_update_ms
};

/**
 * @brief Everything the controller sends to the servos each step.
 * A torque limit of 0 means the servo must not move, ignore its target.
 */
struct GripperOutputs {
  uint16_t rotate_target_counts{};
  uint16_t pinch_target_counts{};
  uint16_t rotate_torque_limit{};
  uint16_t pinch_torque_limit{};
};

/** @brief Moves the gripper smoothly to the commanded position. */
class GripperController {
public:
  explicit GripperController(const GripperParams &params);

  /**
   * @brief Set a new target. Positions are limited to the min/max params.
   * Repeating the same command is harmless. A different command also clears a
   * stall fault. Commands containing NaN or infinity are ignored.
   */
  void set_command(const GripperCommand &command);

  /** @brief Run one control step. Call every time_step_s seconds. */
  GripperOutputs step(const GripperInputs &inputs);

  /** @brief Get the status from the last step. */
  const GripperStatus &status() const;

private:
  bool moves_rotate() const;
  bool moves_pinch() const;

  void update_measurements(const GripperInputs &inputs);
  void update_timeouts(const GripperInputs &inputs);
  void start_filters();
  void update_stalls(const GripperInputs &inputs);
  void update_state();
  GripperOutputs make_outputs() const;

  GripperParams params_;
  GripperCommand command_;
  GripperStatus status_;

  ReferenceFilter rotate_filter_;
  ReferenceFilter pinch_filter_;

  bool has_command_{false};     // Do not move before the first command
  bool new_command_{false};     // Restart the stall timers on the next step
  bool filters_started_{false}; // Filters start at the measured position

  bool rotate_arrived_{false};
  bool pinch_arrived_{false};
  bool pinch_gripping_{false}; // Pinch is blocked by an object

  uint32_t rotate_free_ms_{}; // Last time the axis was not stalled
  uint32_t pinch_free_ms_{};
};

} // namespace vortex::control

#endif // GRIPPER_CONTROLLER__LIB__GRIPPER_CONTROLLER_HPP_
