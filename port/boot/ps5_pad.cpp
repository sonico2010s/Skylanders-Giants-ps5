#include "ps5_pad.h"

#include <rex/cvar.h>
#include <rex/logging.h>

#include <cstring>
#include <mutex>

#if defined(__PROSPERO__)
extern "C" {
int sceUserServiceInitialize(const void* parameters);
int sceUserServiceGetInitialUser(int* user);
int scePadInit(void);
int scePadOpen(int user, int type, int index, const void* parameters);
int scePadReadState(int handle, void* data);
int scePadSetVibration(int handle, const void* motors);
}
#endif

namespace ps5 {
namespace {

constexpr auto kDevice = static_cast<rex::input::DeviceId>(0x50533500);
std::mutex pad_mutex;
#if defined(__PROSPERO__)
int shared_handle = -1;  // the console opens a controller once
#endif

#if defined(__PROSPERO__)
// The start of ScePadData, and where "connected" is in it.
struct PadData {
  uint32_t buttons;
  uint8_t left_x, left_y, right_x, right_y, l2, r2;
  uint8_t rest[66];
  uint8_t connected;
  uint8_t tail[179];
};
static_assert(sizeof(PadData) == 256 && offsetof(PadData, connected) == 76);

uint16_t xbox_buttons(uint32_t pad) {
  using namespace rex::input;
  static constexpr struct {
    uint32_t pad;
    uint16_t xbox;
  } kMap[] = {
      {0x0010, X_INPUT_GAMEPAD_DPAD_UP},       {0x0040, X_INPUT_GAMEPAD_DPAD_DOWN},
      {0x0080, X_INPUT_GAMEPAD_DPAD_LEFT},     {0x0020, X_INPUT_GAMEPAD_DPAD_RIGHT},
      {0x0008, X_INPUT_GAMEPAD_START},         {0x100000, X_INPUT_GAMEPAD_BACK},  // touchpad
      {0x0002, X_INPUT_GAMEPAD_LEFT_THUMB},    {0x0004, X_INPUT_GAMEPAD_RIGHT_THUMB},
      {0x0400, X_INPUT_GAMEPAD_LEFT_SHOULDER}, {0x0800, X_INPUT_GAMEPAD_RIGHT_SHOULDER},
      {0x4000, X_INPUT_GAMEPAD_A},             {0x2000, X_INPUT_GAMEPAD_B},
      {0x8000, X_INPUT_GAMEPAD_X},             {0x1000, X_INPUT_GAMEPAD_Y},
  };
  uint16_t out = 0;
  for (const auto& entry : kMap)
    if (pad & entry.pad)
      out |= entry.xbox;
  return out;
}

// 0..255 with up and left at 0, to -32768..32767 with up and right positive.
int16_t axis(uint8_t value) {
  return int16_t(int(value) * 257 - 32768);
}
#endif

}  // namespace

X_STATUS PadDriver::Setup() {
#if defined(__PROSPERO__)
  sceUserServiceInitialize(nullptr);  // fails harmlessly when already done
  int user = -1;
  const int found = sceUserServiceGetInitialUser(&user);
  scePadInit();
  if (shared_handle < 0)
    shared_handle = scePadOpen(user, 0, 0, nullptr);
  handle_ = shared_handle;
  if (handle_ < 0)
    REXLOG_ERROR("pad: open failed {:08X} (user {} {:08X})", uint32_t(handle_), user,
                 uint32_t(found));
  else
    REXLOG_INFO("pad: user {} handle {}", user, handle_);
#endif
  // Without a pad the game still sees an idle controller.
  return X_STATUS_SUCCESS;
}

void PadDriver::EnumerateDevices(std::vector<rex::input::DeviceInfo>& out) {
  rex::input::DeviceInfo info;
  info.id = kDevice;
  info.name = "DualSense";
  out.push_back(info);
}

X_RESULT PadDriver::GetDeviceState(rex::input::DeviceId id, rex::input::X_INPUT_STATE* out) {
  if (id != kDevice)
    return X_ERROR_DEVICE_NOT_CONNECTED;
  if (!out)
    return X_ERROR_SUCCESS;
  std::memset(out, 0, sizeof(*out));
#if defined(__PROSPERO__)
  std::lock_guard<std::mutex> lock(pad_mutex);
  PadData data = {};
  if (handle_ >= 0 && scePadReadState(handle_, &data) == 0 && data.connected) {
    out->gamepad.buttons = xbox_buttons(data.buttons);
    // Touchpad + R1 switches between 30 frames a second, as on the console,
    // and 60, to compare the game's speed.
    const bool combo = (data.buttons & 0x100800) == 0x100800;
    if (combo && !combo_held_) {
      const bool to60 = rex::cvar::GetFlagByName("frame_rate_limit") != "60";
      rex::cvar::SetFlagByName("frame_rate_limit", to60 ? "60" : "30");
      REXLOG_INFO("pad: frame rate limit now {}", to60 ? 60 : 30);
    }
    combo_held_ = combo;
    out->gamepad.left_trigger = data.l2;
    out->gamepad.right_trigger = data.r2;
    out->gamepad.thumb_lx = axis(data.left_x);
    out->gamepad.thumb_ly = int16_t(-1 - axis(data.left_y));
    out->gamepad.thumb_rx = axis(data.right_x);
    out->gamepad.thumb_ry = int16_t(-1 - axis(data.right_y));
    if (data.buttons && !pressed_once_) {
      pressed_once_ = true;
      REXLOG_INFO("pad: first button press {:08X}", data.buttons);
    }
  }
  uint32_t now[2] = {};
  static_assert(sizeof(out->gamepad) >= sizeof(now));
  std::memcpy(now, &out->gamepad, sizeof(now));
  if (now[0] != last_[0] || now[1] != last_[1]) {
    last_[0] = now[0];
    last_[1] = now[1];
    ++packet_;
  }
  out->packet_number = packet_;
#endif
  return X_ERROR_SUCCESS;
}

X_RESULT PadDriver::GetDeviceCapabilities(rex::input::DeviceId id, uint32_t,
                                          rex::input::X_INPUT_CAPABILITIES* out) {
  if (id != kDevice)
    return X_ERROR_DEVICE_NOT_CONNECTED;
  if (out) {
    std::memset(out, 0, sizeof(*out));
    out->type = 0x01;      // gamepad
    out->sub_type = 0x01;  // standard
    out->gamepad.buttons = 0xF3FF;
    out->gamepad.left_trigger = 0xFF;
    out->gamepad.right_trigger = 0xFF;
    out->gamepad.thumb_lx = int16_t(0x7FFF);
    out->gamepad.thumb_ly = int16_t(0x7FFF);
    out->gamepad.thumb_rx = int16_t(0x7FFF);
    out->gamepad.thumb_ry = int16_t(0x7FFF);
    out->vibration.left_motor_speed = 0xFFFF;
    out->vibration.right_motor_speed = 0xFFFF;
  }
  return X_ERROR_SUCCESS;
}

X_RESULT PadDriver::SetDeviceVibration(rex::input::DeviceId id,
                                       rex::input::X_INPUT_VIBRATION* vibration) {
  if (id != kDevice)
    return X_ERROR_DEVICE_NOT_CONNECTED;
#if defined(__PROSPERO__)
  if (vibration && handle_ >= 0) {
    // The large motor is the Xbox pad's left one.
    const uint8_t motors[2] = {uint8_t(uint16_t(vibration->left_motor_speed) >> 8),
                               uint8_t(uint16_t(vibration->right_motor_speed) >> 8)};
    std::lock_guard<std::mutex> lock(pad_mutex);
    scePadSetVibration(handle_, motors);
  }
#else
  (void)vibration;
#endif
  return X_ERROR_SUCCESS;
}

X_RESULT PadDriver::GetDeviceKeystroke(rex::input::DeviceId id, uint32_t,
                                       rex::input::X_INPUT_KEYSTROKE*) {
  return id == kDevice ? X_ERROR_EMPTY : X_ERROR_DEVICE_NOT_CONNECTED;
}

}  // namespace ps5
