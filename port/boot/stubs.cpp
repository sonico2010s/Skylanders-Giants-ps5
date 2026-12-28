// What the console build does without.
#include <cstdint>
#include <ctime>

#include <rex/cvar.h>
#include <rex/ui/window.h>

// Settings the window and the presenter would define.
REXCVAR_DEFINE_INT32(window_width, 0, "UI/Window", "Window width");
REXCVAR_DEFINE_INT32(window_height, 0, "UI/Window", "Window height");
REXCVAR_DEFINE_INT32(video_mode_width, 1280, "Display", "Guest video mode width");
REXCVAR_DEFINE_INT32(video_mode_height, 720, "Display", "Guest video mode height");
REXCVAR_DEFINE_DOUBLE(video_mode_refresh_rate, 60.0, "Display", "Guest refresh rate");
REXCVAR_DEFINE_STRING(resolution, "", "Graphics", "Resolution preset");

namespace rex::ui {
// There is no window: no presenter is ever given one.
void Window::SetPresenter(Presenter*) {}
}  // namespace rex::ui

// Not exported by any module a title can use: days since 1970, UTC.
extern "C" time_t timegm(struct tm* t) {
  int64_t year = int64_t(t->tm_year) + 1900, month = t->tm_mon;
  year += month / 12;
  month %= 12;
  if (month < 0) {
    month += 12;
    --year;
  }
  const int64_t y = year - (month < 2);
  const int64_t era = (y >= 0 ? y : y - 399) / 400;
  const int64_t yoe = y - era * 400;
  const int64_t doy = (153 * (month >= 2 ? month - 2 : month + 10) + 2) / 5 + t->tm_mday - 1;
  const int64_t days = era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
  return time_t(((days * 24 + t->tm_hour) * 60 + t->tm_min) * 60 + t->tm_sec);
}
