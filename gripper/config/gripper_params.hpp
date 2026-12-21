#ifndef GRIPPER_PARAMS_HPP_
#define GRIPPER_PARAMS_HPP_

#include "gripper_controller/lib/gripper_controller.hpp"

namespace vortex::control {

/**
 * @brief Settings for our gripper.
 */
inline constexpr GripperParams gripper_params{
    // omega: higher is faster, keep omega * time_step_s below 0.1.
    // zeta: keep at 1 or above to avoid overshoot.
    .rotate_filter = {.omega = 5.0f, .zeta = 1.0f},
    .pinch_filter = {.omega = 5.0f, .zeta = 1.0f},

    .rotate_min = -1.57f, // [rad]
    .rotate_max = 1.57f,  // [rad]
    .pinch_min = 0.0f,    // [rad]
    .pinch_max = 1.0f,    // [rad]

    .rotate_zero_counts = 2048,
    .pinch_zero_counts = 2048,

    .moving_torque_limit = 300,
    .holding_torque_limit = 150,

    .time_step_s = 0.01f, // 100 Hz

    .stall_time_ms = 500,
    .servo_timeout_ms = 200,
};

} // namespace vortex::control

#endif // GRIPPER_PARAMS_HPP_
