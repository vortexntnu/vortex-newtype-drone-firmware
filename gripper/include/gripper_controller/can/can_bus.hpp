#ifndef GRIPPER_CONTROLLER__CAN__CAN_BUS_HPP_
#define GRIPPER_CONTROLLER__CAN__CAN_BUS_HPP_

#include <array>
#include <cstdint>

namespace vortex::control {

/** @brief The package format we send and recive msgs on Canbus. */
struct CanFrame {
  uint32_t id{};
  uint8_t length{};
  std::array<uint8_t, 8> data{};
};

/**
 * @brief Interface with Canbus*/
class CanBus {
public:
  virtual ~CanBus() = default;

  /** @brief Queue a frame for sending. Returns false if it could not be. */
  virtual bool send(const CanFrame &frame) = 0;

  /** @brief Get the next received frame. Returns false if none is waiting. */
  virtual bool receive(CanFrame &frame) = 0;
};

} // namespace vortex::control

#endif // GRIPPER_CONTROLLER__CAN__CAN_BUS_HPP_
