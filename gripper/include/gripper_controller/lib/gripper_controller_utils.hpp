#ifndef GRIPPER_CONTROLLER__LIB__GRIPPER_CONTROLLER_UTILS_HPP_
#define GRIPPER_CONTROLLER__LIB__GRIPPER_CONTROLLER_UTILS_HPP_

#include <cstdint>

namespace vortex::control {

/** @brief Servo counts in one full turn.. */
inline constexpr uint16_t counts_per_revolution = 4096; // PLACEHOLDER

/** @brief Convert an angle to servo counts |*/
uint16_t radians_to_counts(float radians, uint16_t zero_counts);

/** @brief Convert servo counts to an angle. */
float counts_to_radians(uint16_t counts, uint16_t zero_counts);

} // namespace vortex::control

#endif // GRIPPER_CONTROLLER__LIB__GRIPPER_CONTROLLER_UTILS_HPP_
