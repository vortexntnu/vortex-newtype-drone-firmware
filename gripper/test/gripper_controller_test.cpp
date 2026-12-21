// PC test of the gripper controller with two simulated servos.
//
// Run from the gripper/ folder:
//   g++ -std=c++20 -Wall -Wextra -Iinclude -Iconfig test/*.cpp src/lib/*.cpp -o /tmp/gripper_test
//   /tmp/gripper_test

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <limits>

#include "gripper_controller/lib/gripper_controller.hpp"
#include "gripper_controller/lib/gripper_controller_utils.hpp"
#include "gripper_params.hpp"

using namespace vortex::control;

namespace {

int failures = 0;

void check(bool ok, const char *name) {
  std::printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
  failures += ok ? 0 : 1;
}

// Own values, so tuning config/gripper_params.hpp does not break the tests.
constexpr GripperParams params{
    .rotate_filter = {.omega = 5.0f, .zeta = 1.0f},
    .pinch_filter = {.omega = 5.0f, .zeta = 1.0f},
    .rotate_min = -1.5f,
    .rotate_max = 1.5f,
    .pinch_min = 0.0f,
    .pinch_max = 1.0f,
    .rotate_zero_counts = 2048,
    .pinch_zero_counts = 1000,
    .moving_torque_limit = 300,
    .holding_torque_limit = 150,
    .time_step_s = 0.01f,
    .stall_time_ms = 500,
    .servo_timeout_ms = 200,
};

/** Follows its target, but cannot go above `wall`. */
struct FakeServo {
  int position;
  int wall{4095};
  bool online{true};
  ServoFeedback feedback{};

  void update(uint16_t target, uint16_t torque_limit, uint32_t now_ms) {
    if (torque_limit > 0) {
      position += std::clamp(target - position, -30, 30);
    }
    const bool blocked = position > wall || (position == wall && target > wall);
    position = std::min(position, wall);
    if (online) {
      feedback.position_counts = static_cast<uint16_t>(position);
      feedback.torque = blocked ? torque_limit : uint16_t{20};
      feedback.last_update_ms = now_ms;
      feedback.received = true;
    }
  }
};

struct Simulation {
  GripperController controller{params};
  FakeServo rotate{2248};
  FakeServo pinch{1100};
  GripperOutputs out{};
  uint32_t now_ms{0};
  int biggest_jump{0};

  void run(int ms) {
    for (int t = 0; t < ms; t += 10) {
      now_ms += 10;
      rotate.update(out.rotate_target_counts, out.rotate_torque_limit, now_ms);
      pinch.update(out.pinch_target_counts, out.pinch_torque_limit, now_ms);
      const GripperOutputs last = out;
      out = controller.step({rotate.feedback, pinch.feedback, now_ms});
      if (last.rotate_torque_limit > 0) {
        biggest_jump = std::max(
            {biggest_jump,
             std::abs(out.rotate_target_counts - last.rotate_target_counts),
             std::abs(out.pinch_target_counts - last.pinch_target_counts)});
      }
    }
  }

  GripperState state() const { return controller.status().state; }
  uint8_t faults() const { return controller.status().faults; }
};

bool near(float a, float b) { return std::fabs(a - b) < 0.02f; }

GripperCommand command(float rotate, float pinch,
                       GripperMode mode = GripperMode::rotate_and_pinch) {
  return {rotate, pinch, mode, 0.02f};
}

void test_utils() {
  bool ok = true;
  for (int c = 0; c < counts_per_revolution; ++c) {
    const auto counts = static_cast<uint16_t>(c);
    ok = ok && radians_to_counts(counts_to_radians(counts, 2048), 2048) == c;
  }
  check(ok, "utils: counts -> radians -> counts gives the same value");
  check(radians_to_counts(-100.0f, 2048) == 0, "utils: limited at the bottom");
  check(radians_to_counts(100.0f, 2048) == 4095, "utils: limited at the top");
}

void test_filter() {
  ReferenceFilter filter(ReferenceFilterParams{5.0f, 1.0f});
  float peak = 0.0f;
  for (int i = 0; i < 500; ++i) {
    peak = std::max(peak, filter.step(1.0f, 0.01f).position);
  }
  check(std::fabs(filter.state().position - 1.0f) < 0.001f, "filter: settles");
  check(peak < 1.0001f, "filter: no overshoot");
}

void test_startup() {
  Simulation sim;
  sim.rotate.online = false;
  sim.run(50);
  check(sim.state() == GripperState::fault && sim.out.rotate_torque_limit == 0 &&
            sim.out.pinch_torque_limit == 0,
        "startup: no torque until both servos have answered");
  sim.rotate.online = true;
  sim.run(1000);
  check(sim.state() == GripperState::idle && sim.rotate.position == 2248 &&
            sim.pinch.position == 1100,
        "startup: stays still until the first command");
}

void test_moving() {
  Simulation sim;
  sim.run(100);
  sim.controller.set_command(command(-1.0f, 0.8f));
  sim.run(200);
  check(sim.state() == GripperState::moving && sim.out.rotate_torque_limit == 300,
        "move: moving with moving torque");
  sim.run(4000);
  check(sim.state() == GripperState::holding &&
            near(sim.controller.status().rotate, -1.0f) &&
            near(sim.controller.status().pinch, 0.8f),
        "move: arrives at the target");
  check(sim.out.rotate_torque_limit == 150, "move: holding torque when arrived");
  check(sim.biggest_jump < 30, "move: no jumps");

  sim.controller.set_command(command(9.0f, -9.0f));
  sim.run(5000);
  check(near(sim.controller.status().rotate, 1.5f) &&
            near(sim.controller.status().pinch, 0.0f),
        "move: target limited to min/max");

  const float nan = std::numeric_limits<float>::quiet_NaN();
  sim.controller.set_command(command(nan, 0.5f));
  sim.run(1000);
  check(near(sim.controller.status().rotate, 1.5f) &&
            near(sim.controller.status().pinch, 0.0f),
        "move: NaN command is ignored");
}

void test_modes() {
  Simulation sim;
  // Command arrives before the servos have answered.
  sim.controller.set_command(command(-0.5f, 0.9f, GripperMode::only_rotate));
  sim.run(4000);
  check(near(sim.controller.status().rotate, -0.5f) && sim.pinch.position == 1100,
        "mode: only_rotate leaves pinch alone");
  sim.controller.set_command(command(1.0f, 0.9f, GripperMode::only_pinch));
  sim.run(4000);
  check(near(sim.controller.status().rotate, -0.5f) &&
            near(sim.controller.status().pinch, 0.9f),
        "mode: only_pinch leaves rotate alone");
}

void test_grip_object() {
  Simulation sim;
  sim.pinch.wall = 1300;
  sim.run(100);
  for (int i = 0; i < 40; ++i) { // The drone repeats the same command
    sim.controller.set_command(command(0.0f, 1.0f));
    sim.run(100);
  }
  check(sim.state() == GripperState::holding && sim.faults() == 0 &&
            sim.out.pinch_torque_limit == 150,
        "grip: blocked pinch means holding, with holding torque");
  sim.controller.set_command(command(0.0f, 0.0f));
  sim.run(4000);
  check(near(sim.controller.status().pinch, 0.0f), "grip: can open again");
}

void test_rotate_stall() {
  Simulation sim;
  sim.rotate.wall = 2400;
  sim.run(100);
  sim.controller.set_command(command(1.5f, 0.5f));
  sim.run(3000);
  check(sim.state() == GripperState::fault && sim.faults() == fault_rotate_stall,
        "stall: blocked rotate is a fault");
  check(sim.out.rotate_target_counts == 2400 &&
            sim.out.rotate_torque_limit == 150,
        "stall: stops pushing");
  sim.controller.set_command(command(1.5f, 0.5f));
  sim.run(100);
  check(sim.state() == GripperState::fault, "stall: same command does not clear");
  sim.controller.set_command(command(0.0f, 0.5f));
  sim.run(4000);
  check(sim.state() == GripperState::holding && sim.faults() == 0 &&
            near(sim.controller.status().rotate, 0.0f),
        "stall: a different command clears it");
}

void test_timeout() {
  Simulation sim;
  sim.run(100);
  sim.controller.set_command(command(-1.0f, 0.5f));
  sim.run(500);
  sim.pinch.online = false;
  sim.run(400);
  check(sim.state() == GripperState::fault &&
            sim.faults() == fault_pinch_timeout,
        "timeout: silent servo is a fault");
  const uint16_t held = sim.out.rotate_target_counts;
  sim.run(500);
  check(sim.out.rotate_target_counts == held, "timeout: gripper stands still");
  sim.pinch.online = true;
  sim.run(4000);
  check(sim.state() == GripperState::holding &&
            near(sim.controller.status().rotate, -1.0f),
        "timeout: continues when the servo answers again");
}

} // namespace

int main() {
  static_assert(gripper_params.rotate_filter.omega * gripper_params.time_step_s <
                0.1f);
  test_utils();
  test_filter();
  test_startup();
  test_moving();
  test_modes();
  test_grip_object();
  test_rotate_stall();
  test_timeout();
  std::printf("\n%s (%d failed)\n", failures == 0 ? "ALL PASSED" : "FAILED",
              failures);
  return failures == 0 ? 0 : 1;
}
