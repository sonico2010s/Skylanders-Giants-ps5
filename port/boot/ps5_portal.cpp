#include "ps5_portal.h"

#include "portal/xam_bridge.h"
#include "portal/xbox_frame.h"

#include <rex/kernel/xam/noncontroller.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <deque>
#include <mutex>
#include <shared_mutex>
#include <thread>

#if defined(__PROSPERO__)
// Imported by the title (stubs/libSceUsbd_stub.c): the loader binds these when
// the system module comes in. A title cannot look symbols up while it runs.
extern "C" {
int sceSysmoduleLoadModule(uint16_t id);
int sceUsbdInit();
long sceUsbdGetDeviceList(void***);
void sceUsbdFreeDeviceList(void**, int);
int sceUsbdGetDeviceDescriptor(void*, void*);
int sceUsbdGetActiveConfigDescriptor(void*, void**);
void sceUsbdFreeConfigDescriptor(void*);
int sceUsbdOpen(void*, void**);
void sceUsbdClose(void*);
int sceUsbdKernelDriverActive(void*, int);
int sceUsbdDetachKernelDriver(void*, int);
int sceUsbdClaimInterface(void*, int);
int sceUsbdReleaseInterface(void*, int);
int sceUsbdControlTransfer(void*, uint8_t, uint8_t, uint16_t, uint16_t, uint8_t*, int, unsigned);
int sceUsbdInterruptTransfer(void*, uint8_t, uint8_t*, int, int*, unsigned);
}
#endif

namespace ps5 {
namespace {

using skylanders::portal::kFrameSize;
using skylanders::portal::Report;
using Frame = std::array<uint8_t, kFrameSize>;

constexpr uint16_t kVendor = 0x1430;
constexpr uint16_t kXbox360 = 0x1F17;  // speaks the game's own frames
constexpr uint16_t kHid = 0x0150;      // PS3, PS4, Wii, Wii U: 32-byte HID reports

// libusb's structs, as far as they are read here.
struct DeviceDescriptor {
  uint8_t length, type;
  uint16_t usb;
  uint8_t device_class, sub_class, protocol, max_packet;
  uint16_t vendor, product, release;
  uint8_t manufacturer, product_string, serial, configurations;
};
struct Endpoint {
  uint8_t length, type, address, attributes;
  uint16_t max_packet;
  uint8_t interval, refresh, synch;
  const uint8_t* extra;
  int extra_length;
};
struct Setting {
  uint8_t length, type, number, alternate, endpoints, device_class, sub_class, protocol, string;
  const Endpoint* endpoint;
  const uint8_t* extra;
  int extra_length;
};
struct Interface {
  const Setting* setting;
  int settings;
};
struct Config {
  uint8_t length, type;
  uint16_t total_length;
  uint8_t interfaces, value, string, attributes, max_power;
  const Interface* interface;
  const uint8_t* extra;
  int extra_length;
};

constexpr uint32_t kTimedOut = 0x80240007;  // LIBUSB_ERROR_TIMEOUT in the console's numbers

std::atomic<rex::kernel::xam::NonControllerHandler*> g_emulated{nullptr};
std::atomic<bool> g_real{false};

class Portal final : public rex::kernel::xam::NonControllerHandler,
                     public skylanders::portal::PortalDevice {
 public:
  Portal(const UsbApi& api, PortalLog log) : usb_(api), log_(log) {
    std::thread([this] { Run(); }).detach();
  }

  // The game's side.
  uint32_t Read(uint32_t id, std::span<uint8_t> buffer, uint32_t& bytes_read,
                uint16_t& state) override {
    std::lock_guard<std::mutex> game(game_mutex_);
    const uint16_t product = product_.load();
    if (!product) {
      if (auto* other = g_emulated.load()) return other->Read(id, buffer, bytes_read, state);
      return skylanders::portal::kXamDeviceNotConnected;
    }
    if (product != kXbox360) return bridge_.Read(this, buffer, bytes_read, state);
    Frame frame;
    bytes_read = 0;
    if (Take(frame)) {
      bytes_read = uint32_t(std::min(buffer.size(), frame.size()));
      std::memcpy(buffer.data(), frame.data(), bytes_read);
    }
    state = bytes_read ? 1 : 0;
    return skylanders::portal::kXamSuccess;
  }

  uint32_t Write(uint32_t id, std::span<const uint8_t> buffer) override {
    std::lock_guard<std::mutex> game(game_mutex_);
    const uint16_t product = product_.load();
    if (!product) {
      if (auto* other = g_emulated.load()) return other->Write(id, buffer);
      return skylanders::portal::kXamDeviceNotConnected;
    }
    if (product != kXbox360) return bridge_.Write(this, buffer);
    uint8_t data[64];
    const int length = int(std::min(buffer.size(), sizeof(data)));
    std::memcpy(data, buffer.data(), length);
    std::shared_lock<std::shared_mutex> device(device_mutex_);
    if (!handle_) return skylanders::portal::kXamDeviceNotConnected;
    int sent = 0;
    Note(usb_.InterruptTransfer(handle_, out_, data, length, &sent, 100), "write");
    return skylanders::portal::kXamSuccess;
  }

  // A HID portal, as the frame bridge sees it (reached from Read and Write).
  void Write(const Report& report) override {
    Report data = report;
    std::shared_lock<std::shared_mutex> device(device_mutex_);
    if (!handle_) return;
    // SET_REPORT: these portals ignore commands on an interrupt pipe.
    const int sent = usb_.ControlTransfer(handle_, 0x21, 0x09, 0x0200, interface_, data.data(),
                                          int(data.size()), 100);
    Note(sent < 0 ? sent : 0, "command");
  }

  Report Read() override {
    Report report{};  // all zeros: nothing new
    Frame frame;
    if (Take(frame)) std::memcpy(report.data(), frame.data(), report.size());
    return report;
  }

 private:
  void Say(const char* format, ...) {
    char line[200];
    va_list arguments;
    va_start(arguments, format);
    std::vsnprintf(line, sizeof(line), format, arguments);
    va_end(arguments);
    log_(line);
  }

  void Note(int result, const char* what) {
    if (result >= 0 || uint32_t(result) == kTimedOut) return;
    if (errors_.fetch_add(1) < 8) Say("portal: %s failed %08x", what, unsigned(result));
  }

  // Replies to commands in order, then the newest status report: the portal
  // sends those all the time, and only the last one counts.
  bool Take(Frame& out) {
    std::lock_guard<std::mutex> lock(queue_mutex_);
    if (!replies_.empty()) {
      out = replies_.front();
      replies_.pop_front();
      return true;
    }
    if (!have_status_) return false;
    have_status_ = false;
    out = status_;
    return true;
  }

  void Put(const Frame& frame, uint8_t kind) {
    std::lock_guard<std::mutex> lock(queue_mutex_);
    if (kind == 'S') {
      status_ = frame;
      have_status_ = true;
      return;
    }
    if (replies_.size() >= 64) replies_.pop_front();
    replies_.push_back(frame);
  }

  bool Open() {
    void** list = nullptr;
    const long count = usb_.GetDeviceList(&list);
    if (count != last_count_) {
      last_count_ = count;
      Say("portal: %ld USB devices", count);
      for (long i = 0; i < count; ++i) {
        DeviceDescriptor d{};
        if (usb_.GetDeviceDescriptor(list[i], &d) == 0)
          Say("portal: USB %04x:%04x class %02x", d.vendor, d.product, d.device_class);
      }
    }
    for (long i = 0; i < count && !handle_; ++i) {
      DeviceDescriptor d{};
      if (usb_.GetDeviceDescriptor(list[i], &d) != 0 || d.vendor != kVendor ||
          (d.product != kXbox360 && d.product != kHid))
        continue;
      uint8_t in = 0x81, out = d.product == kXbox360 ? 0x02 : 0x01, number = 0;
      void* config_memory = nullptr;
      if (usb_.GetActiveConfigDescriptor(list[i], &config_memory) == 0 && config_memory) {
        const auto* config = static_cast<const Config*>(config_memory);
        if (config->interfaces && config->interface[0].settings) {
          const Setting& setting = config->interface[0].setting[0];
          number = setting.number;
          bool has_in = false, has_out = false;
          for (int e = 0; e < setting.endpoints; ++e) {
            const Endpoint& endpoint = setting.endpoint[e];
            if ((endpoint.attributes & 3) != 3) continue;  // interrupt only
            if (endpoint.address & 0x80) {
              if (!has_in) in = endpoint.address, has_in = true;
            } else if (!has_out) {
              out = endpoint.address, has_out = true;
            }
          }
        }
        usb_.FreeConfigDescriptor(config_memory);
      }
      void* handle = nullptr;
      int result = usb_.Open(list[i], &handle);
      if (result != 0 || !handle) {
        if (open_errors_++ < 3) Say("portal: open failed %08x", unsigned(result));
        continue;
      }
      if (usb_.KernelDriverActive(handle, number) == 1)
        Say("portal: detaching the system's driver: %08x",
            unsigned(usb_.DetachKernelDriver(handle, number)));
      result = usb_.ClaimInterface(handle, number);
      if (result != 0) {
        if (open_errors_++ < 3) Say("portal: claim failed %08x", unsigned(result));
        usb_.Close(handle);
        continue;
      }
      std::unique_lock<std::shared_mutex> device(device_mutex_);
      handle_ = handle;
      interface_ = number;
      in_ = in;
      out_ = out;
      errors_.store(0);
      product_.store(d.product);
      g_real.store(true);
      Say("portal: opened %04x:%04x, endpoints in %02x out %02x", d.vendor, d.product, in, out);
    }
    if (list) usb_.FreeDeviceList(list, 1);
    return handle_ != nullptr;
  }

  void Close() {
    product_.store(0);
    g_real.store(false);
    std::unique_lock<std::shared_mutex> device(device_mutex_);
    usb_.ReleaseInterface(handle_, interface_);
    usb_.Close(handle_);
    handle_ = nullptr;
    last_count_ = -1;
  }

  // Opens a portal when there is none and reads what it sends.
  void Run() {
    int failures = 0, frames = 0;
    for (;;) {
      if (!handle_) {
        if (!Open()) std::this_thread::sleep_for(std::chrono::seconds(2));
        failures = 0;
        continue;
      }
      Frame frame{};
      int got = 0;
      const int result =
          usb_.InterruptTransfer(handle_, in_, frame.data(), int(frame.size()), &got, 100);
      if (result == 0 && got > 0) {
        failures = 0;
        if (++frames == 1) Say("portal: first answer");
        // An Xbox 360 frame has its 0B 14 header before the report.
        Put(frame, product_.load() == kXbox360 ? frame[2] : frame[0]);
      } else if (result != 0 && uint32_t(result) != kTimedOut) {
        Note(result, "read");
        if (++failures >= 20) {
          Say("portal: gone");
          Close();
        } else {
          std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
      }
    }
  }

  const UsbApi usb_;
  const PortalLog log_;
  std::mutex game_mutex_;            // the game's calls
  std::shared_mutex device_mutex_;   // shared: transfers; exclusive: open, close
  skylanders::portal::XamBridge bridge_;
  void* handle_ = nullptr;           // changed by Run only
  uint8_t interface_ = 0, in_ = 0, out_ = 0;
  std::atomic<uint16_t> product_{0};
  std::atomic<int> errors_{0};
  int open_errors_ = 0;
  long last_count_ = -1;
  std::mutex queue_mutex_;
  std::deque<Frame> replies_;
  Frame status_{};
  bool have_status_ = false;
};

}  // namespace

void SetEmulatedPortal(rex::kernel::xam::NonControllerHandler* emulated) { g_emulated = emulated; }
bool RealPortalConnected() { return g_real; }

void InstallPortal(const UsbApi& api, PortalLog log) {
  // Lives as long as the program: the game may call it until the end.
  rex::kernel::xam::RegisterNonControllerHandler(new Portal(api, log));
}

bool InstallPortal(PortalLog log) {
#if defined(__PROSPERO__)
  char line[160];
  // 0xB7 is the USB library's system module.
  const int loaded = sceSysmoduleLoadModule(0x00B7);
  std::snprintf(line, sizeof(line), "portal: system module: %08x", unsigned(loaded));
  log(line);
  UsbApi api{};
  bool all = loaded >= 0;
  auto bind = [&](auto& function, auto* imported, const char* name) {
    // An import the loader left unbound reads as zero; calling it would crash.
    void* volatile address = reinterpret_cast<void*>(imported);
    if (!address) {
      std::snprintf(line, sizeof(line), "portal: %s not bound", name);
      log(line);
      all = false;
    }
    function = reinterpret_cast<std::remove_reference_t<decltype(function)>>(address);
  };
#define BIND(field, name) bind(api.field, &name, #name)
  BIND(Init, sceUsbdInit);
  BIND(GetDeviceList, sceUsbdGetDeviceList);
  BIND(FreeDeviceList, sceUsbdFreeDeviceList);
  BIND(GetDeviceDescriptor, sceUsbdGetDeviceDescriptor);
  BIND(GetActiveConfigDescriptor, sceUsbdGetActiveConfigDescriptor);
  BIND(FreeConfigDescriptor, sceUsbdFreeConfigDescriptor);
  BIND(Open, sceUsbdOpen);
  BIND(Close, sceUsbdClose);
  BIND(KernelDriverActive, sceUsbdKernelDriverActive);
  BIND(DetachKernelDriver, sceUsbdDetachKernelDriver);
  BIND(ClaimInterface, sceUsbdClaimInterface);
  BIND(ReleaseInterface, sceUsbdReleaseInterface);
  BIND(ControlTransfer, sceUsbdControlTransfer);
  BIND(InterruptTransfer, sceUsbdInterruptTransfer);
#undef BIND
  if (!all) return false;
  log("portal: starting the USB library");
  const int started = api.Init();
  std::snprintf(line, sizeof(line), "portal: USB library ready: %08x", unsigned(started));
  log(line);
  if (started < 0) return false;
  InstallPortal(api, log);
  return true;
#else
  (void)log;
  return false;
#endif
}

}  // namespace ps5
