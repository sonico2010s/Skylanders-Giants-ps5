// What the PC's menus call that the console does not have: SDL, a window and
// the Windows USB drivers. Each answers "nothing there".
#include <SDL3/SDL.h>

#include <rex/ui/window.h>

#include "portal/usb/winusb_portal_io.h"
#include "portal/usb/xbox360_portal.h"

extern "C" {
const char* SDL_GetError(void) { return "no SDL on the console"; }
void SDL_free(void*) {}
SDL_InitFlags SDL_WasInit(SDL_InitFlags) { return 0; }
bool SDL_InitSubSystem(SDL_InitFlags) { return false; }
void SDL_QuitSubSystem(SDL_InitFlags) {}
bool SDL_SetHint(const char*, const char*) { return false; }
bool SDL_PushEvent(SDL_Event*) { return false; }
SDL_DisplayID* SDL_GetDisplays(int* count) {
  if (count)
    *count = 0;
  return nullptr;
}
SDL_DisplayID SDL_GetPrimaryDisplay(void) { return 0; }
const char* SDL_GetDisplayName(SDL_DisplayID) { return nullptr; }
const SDL_DisplayMode* SDL_GetDesktopDisplayMode(SDL_DisplayID) { return nullptr; }
SDL_Window** SDL_GetWindows(int* count) {
  if (count)
    *count = 0;
  return nullptr;
}
SDL_Window* SDL_GetWindowParent(SDL_Window*) { return nullptr; }
bool SDL_SetWindowIcon(SDL_Window*, SDL_Surface*) { return false; }
SDL_AudioStream* SDL_OpenAudioDeviceStream(SDL_AudioDeviceID, const SDL_AudioSpec*,
                                           SDL_AudioStreamCallback, void*) {
  return nullptr;
}
bool SDL_ResumeAudioStreamDevice(SDL_AudioStream*) { return false; }
bool SDL_PutAudioStreamData(SDL_AudioStream*, const void*, int) { return false; }
void SDL_DestroyAudioStream(SDL_AudioStream*) {}
const char* SDL_GetKeyName(SDL_Keycode) { return ""; }
SDL_Keycode SDL_GetKeyFromScancode(SDL_Scancode, SDL_Keymod, bool) { return 0; }
SDL_IOStream* SDL_IOFromConstMem(const void*, size_t) { return nullptr; }
SDL_Surface* SDL_LoadPNG_IO(SDL_IOStream*, bool) { return nullptr; }
void SDL_DestroySurface(SDL_Surface*) {}
}  // extern "C"

// The menus' drawer has no window, so none of these is reached.
namespace rex::ui {
void Window::AddInputListener(WindowInputListener*, size_t) {}
void Window::RemoveInputListener(WindowInputListener*) {}
void Window::CaptureMouse() {}
void Window::ReleaseMouse() {}
void Window::SetTextInputActive(bool) {}
}  // namespace rex::ui

namespace skylanders::portal {
Xbox360Portal::Xbox360Portal() = default;
Xbox360Portal::~Xbox360Portal() = default;
void Xbox360Portal::Close() {}
bool Xbox360Portal::Read(std::span<uint8_t>, uint32_t& bytes_read) {
  bytes_read = 0;
  return false;
}
bool Xbox360Portal::Write(std::span<const uint8_t>) { return false; }
WinUsbPortalIo::WinUsbPortalIo(uint16_t) {}
WinUsbPortalIo::~WinUsbPortalIo() = default;
void WinUsbPortalIo::Close() {}
bool WinUsbPortalIo::SetReport(const uint8_t*, size_t) { return false; }
int WinUsbPortalIo::Read(uint8_t*, size_t) { return -1; }
bool WinUsbPortalIo::WriteInterrupt(const uint8_t*, size_t) { return false; }
}  // namespace skylanders::portal

#if defined(__PROSPERO__)
// Only "open this folder in the desktop" would start another program.
extern "C" int execlp(const char*, const char*, ...) { return -1; }
// Likewise: restarting the game, mods and problem reports of the PC, none of
// which the console offers. Defined here so they are not imported.
extern "C" int fork(void) { return -1; }
extern "C" int setsid(void) { return -1; }
extern "C" int waitpid(int, int*, int) { return -1; }
extern "C" int kill(int, int) { return -1; }
extern "C" int dup2(int, int) { return -1; }
extern "C" int gethostname(char* name, unsigned long size) {
  if (size)
    name[0] = 0;
  return 0;
}
#endif
