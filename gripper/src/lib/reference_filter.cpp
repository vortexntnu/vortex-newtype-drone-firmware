#include <gripper_controller/lib/reference_filter.hpp>

namespace vortex::control {

ReferenceFilter::ReferenceFilter(const ReferenceFilterParams &params)
    : params_(params) {}

void ReferenceFilter::reset(float position) {
  state_.position = position;
  state_.velocity = 0.0f;
  state_.acceleration = 0.0f;
}

const ReferenceState &ReferenceFilter::step(float target, float dt) {
  const float omega = params_.omega;
  const float damping = 2.0f * params_.zeta + 1.0f;

  const float jerk = omega * omega * omega * (target - state_.position) -
                     damping * omega * omega * state_.velocity -
                     damping * omega * state_.acceleration;

  state_.position += state_.velocity * dt;
  state_.velocity += state_.acceleration * dt;
  state_.acceleration += jerk * dt;

  return state_;
}

const ReferenceState &ReferenceFilter::state() const { return state_; }

} // namespace vortex::control
