#include "gripper_controller/lib/gripper_controller_utils.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace vortex::control {

constexpr float radians_per_count = 2.0f * std::numbers::pi_v<float> /
                                    static_cast<float>(counts_per_revolution);

uint16_t radians_to_counts(float radians, uint16_t zero_counts) {
  const float counts =
      static_cast<float>(zero_counts) + radians / radians_per_count;

  const float max_counts = static_cast<float>(counts_per_revolution - 1);
  return static_cast<uint16_t>(
      std::lround(std::clamp(counts, 0.0f, max_counts)));
}

float counts_to_radians(uint16_t counts, uint16_t zero_counts) {
  const int32_t difference =
      static_cast<int32_t>(counts) - static_cast<int32_t>(zero_counts);
  return static_cast<float>(difference) * radians_per_count;
}

} // namespace vortex::control
