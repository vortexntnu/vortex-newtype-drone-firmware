#ifndef GRIPPER_CONTROLLER__LIB__REFERENCE_FILTER_HPP_
#define GRIPPER_CONTROLLER__LIB__REFERENCE_FILTER_HPP_

namespace vortex::control {

/** @brief Tuning parameters for a ReferenceFilter. */
struct ReferenceFilterParams {
  float omega{};
  float zeta{};
};

/** @brief Output of a ReferenceFilter. */
struct ReferenceState {
  float position{};
  float velocity{};
  float acceleration{};
};

/** @brief Third-order reference model for one axis, stepped with forward Euler. */
class ReferenceFilter {
public:
  explicit ReferenceFilter(const ReferenceFilterParams &params);

  /** @brief Set the position and zero the velocity and acceleration. */
  void reset(float position);

  /** @brief Advance the filter by dt towards target. Returns the new state. */
  const ReferenceState &step(float target, float dt);

  /** @brief Get the current state. */
  const ReferenceState &state() const;

private:
  ReferenceFilterParams params_;
  ReferenceState state_;
};

} // namespace vortex::control

#endif // GRIPPER_CONTROLLER__LIB__REFERENCE_FILTER_HPP_
