#pragma once
// The DualSense as the first Xbox 360 controller (libScePad). On a PC there is
// a controller with nothing pressed.

#include <rex/input/input_driver.h>

namespace ps5 {

using rex::X_RESULT;
using rex::X_STATUS;

class PadDriver final : public rex::input::InputDriver {
 public:
  PadDriver() : InputDriver(nullptr, 0) {}

  X_STATUS Setup() override;
  void EnumerateDevices(std::vector<rex::input::DeviceInfo>& out) override;
  X_RESULT GetDeviceState(rex::input::DeviceId id, rex::input::X_INPUT_STATE* out) override;
  X_RESULT GetDeviceCapabilities(rex::input::DeviceId id, uint32_t flags,
                                 rex::input::X_INPUT_CAPABILITIES* out) override;
  X_RESULT SetDeviceVibration(rex::input::DeviceId id,
                              rex::input::X_INPUT_VIBRATION* vibration) override;
  X_RESULT GetDeviceKeystroke(rex::input::DeviceId id, uint32_t flags,
                              rex::input::X_INPUT_KEYSTROKE* out) override;

 private:
  int handle_ = -1;
  uint32_t packet_ = 0;
  uint32_t last_[2] = {0, 0};
  bool pressed_once_ = false;
  bool combo_held_ = false;
};

}  // namespace ps5
