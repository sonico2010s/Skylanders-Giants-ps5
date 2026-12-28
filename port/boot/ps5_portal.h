// A real Portal of Power on one of the console's USB ports, handed to the game
// through XamInputNonControllerGetRaw/SetRaw.
#pragma once

#include <cstddef>
#include <cstdint>

#include <rex/kernel/xam/noncontroller.h>

namespace ps5 {

// The console's USB library (libSceUsbd), which has libusb's calls and structs.
struct UsbApi {
  int (*Init)();
  long (*GetDeviceList)(void*** list);
  void (*FreeDeviceList)(void** list, int unref);
  int (*GetDeviceDescriptor)(void* device, void* descriptor);
  int (*GetActiveConfigDescriptor)(void* device, void** config);
  void (*FreeConfigDescriptor)(void* config);
  int (*Open)(void* device, void** handle);
  void (*Close)(void* handle);
  int (*KernelDriverActive)(void* handle, int interface_number);
  int (*DetachKernelDriver)(void* handle, int interface_number);
  int (*ClaimInterface)(void* handle, int interface_number);
  int (*ReleaseInterface)(void* handle, int interface_number);
  int (*ControlTransfer)(void* handle, uint8_t type, uint8_t request, uint16_t value,
                         uint16_t index, uint8_t* data, int length, unsigned timeout);
  int (*InterruptTransfer)(void* handle, uint8_t endpoint, uint8_t* data, int length,
                           int* transferred, unsigned timeout);
};

using PortalLog = void (*)(const char* line);

// Looks for a portal now and whenever none is open, and registers the handler
// the game's portal calls go to. False if the console's USB library is missing.
bool InstallPortal(PortalLog log);
// What answers the game while no real portal is plugged in. Call before InstallPortal.
void SetEmulatedPortal(rex::kernel::xam::NonControllerHandler* emulated);
bool RealPortalConnected();
// The same with the library's calls given (tests).
void InstallPortal(const UsbApi& api, PortalLog log);

}  // namespace ps5
