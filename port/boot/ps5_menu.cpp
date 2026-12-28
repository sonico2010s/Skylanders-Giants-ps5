#include "ps5_menu.h"

#include "ps5_portal.h"

#include <rex/cvar.h>
#include <rex/kernel/xam/noncontroller.h>
#include <rex/runtime.h>
#include <rex/system/kernel_state.h>
#include <rex/ui/graphics_provider.h>
#include <rex/ui/imgui_drawer.h>
#include <rex/ui/immediate_drawer.h>
#include <rex/ui/presenter.h>
#include <rex/ui/windowed_app_context.h>
#include <rex/graphics/graphics_system.h>

#include <imgui.h>

#if defined(__PROSPERO__)
#include <ps5platform/elevation.h>
#endif

#include "game/controller_picture.h"
#include "game/game_fonts.h"
#include "game/game_text.h"
#include "game/portal_prompt_watch.h"
#include "game/toy_hats.h"
#include "game/toy_portraits.h"
#include "game/toy_upgrades.h"
#include "portal_rex/menu_draw.h"
#include "portal_rex/player_menu.h"
#include "portal_rex/player_places.h"
#include "portal_rex/portal_menu.h"
#include "portal_rex/portal_menu_input.h"
#include "portal_rex/portal_rex.h"
#include "portal_rex/settings_menu.h"
#include "portal_rex/settings_schema.h"
#include "settings_pages.h"

#include <cstdio>
#include <string>
#include <system_error>
#include <vector>

namespace skylanders {
rex::kernel::xam::NonControllerHandler* EmulatedPortalHandler();
}

namespace ps5 {
namespace {

std::filesystem::path g_figures = "/app0/data/sky";

// What a window's thread would offer: work handed over from other threads.
class LoopContext final : public rex::ui::WindowedAppContext {
 private:
  void NotifyUILoopOfPendingFunctions() override {}  // the loop looks by itself
  void PlatformQuitFromUIThread() override {}
};
LoopContext* g_context = nullptr;
std::unique_ptr<rex::ui::ImmediateDrawer> g_immediate;
std::unique_ptr<rex::ui::ImGuiDrawer> g_drawer;
bool g_auto_open = true, g_real = false;

bool Writable(const std::filesystem::path& dir) {
  std::error_code error;
  std::filesystem::create_directories(dir, error);
  const std::filesystem::path probe = dir / ".write-test";
  FILE* file = std::fopen(probe.c_str(), "wb");
  if (!file)
    return false;
  const bool ok = std::fputc('1', file) != EOF;
  std::fclose(file);
  std::filesystem::remove(probe, error);
  return ok;
}

const unsigned char kRegular[] = {
#include "font_regular_ttf.inc"
};
const unsigned char kBold[] = {
#include "font_bold_ttf.inc"
};

void WriteFont(const char* path, const unsigned char* data, size_t size) {
  std::error_code error;
  if (std::filesystem::file_size(path, error) == size && !error)
    return;
  if (FILE* file = std::fopen(path, "wb")) {
    std::fwrite(data, 1, size, file);
    std::fclose(file);
  }
}

// Settings of the PC's pages that mean nothing on the console: windows, mouse
// and keyboard, Windows' own things.
bool ForTheConsole(const skylanders::Setting& setting) {
  static constexpr const char* kNot[] = {
      "gpu_backend", "fullscreen", "window_size", "resolution", "monitor", "vsync", "host_vsync",
      "vrr", "discord_presence", "audio_channels", "portal_audio", "portal_mode", "bind_settings",
      "scene_size", "portal_figures_dir", "input_backend", "keybind_preset", "mnk_mode",
      // Direct3D's, or comes out wrong.
      "swap_post_effect", "render_target_path_d3d12", "d3d12_adapter"};
  if (setting.key_bind || setting.launcher_only)
    return false;
  if (setting.preset && setting.en == "Preset")
    return false;  // every one of them sets the resolution
  if (setting.en == "Report a problem")
    return false;  // wants a PC's desktop and keyboard
  if (setting.cvar.empty() && setting.action && !setting.confirm_en.empty())
    return false;  // quit and restart need a window
  for (const char* name : kNot)
    if (setting.cvar == name)
      return false;
  // A setting this build doesn't have.
  return setting.cvar.empty() || setting.preset || rex::cvar::GetFlagInfo(setting.cvar);
}

}  // namespace

void ChooseFiguresDir(void (*say)(const char* line)) {
  const std::filesystem::path shared = "/data/sky";
  bool ok = Writable(shared);
#if defined(__PROSPERO__)
  if (!ok) {
    // A title sees only its own folder unless a daemon on the console lets it
    // out (waits up to ten seconds).
    const auto status = ps5_elevation_request(PS5_ELEVATION_FILESYSTEM);
    say(ps5_elevation_status_name(status));
    ok = status == PS5_ELEVATION_OK && Writable(shared);
  }
#endif
  if (ok)
    g_figures = shared;
  else
    Writable(g_figures);
  say(ok ? "figures: /data/sky"
         : "figures: /data/sky is closed to this title, using /app0/data/sky");
}

std::unique_ptr<rex::system::IInputSystem> CreateMenuInput() {
  return skylanders::CreatePortalMenuInputSystem(false);
}

std::unique_ptr<rex::input::InputDriver> WrapForMenus(
    std::unique_ptr<rex::input::InputDriver> pad) {
  return skylanders::WrapForPortalMenu(std::move(pad), true);
}

void StartMenus(rex::Runtime& runtime, rex::ui::Presenter* presenter,
                const std::filesystem::path& game, const std::filesystem::path& settings) {
  // The emulated portal answers the game; a real one, when plugged in, instead.
  skylanders::InstallPortal(g_figures);
  SetEmulatedPortal(skylanders::EmulatedPortalHandler());
  auto* graphics = static_cast<rex::graphics::GraphicsSystem*>(runtime.graphics_system());
  if (!presenter || !graphics || !graphics->provider())
    return;
  std::error_code error;
  std::filesystem::create_directories("/app0/fonts", error);
  WriteFont("/app0/fonts/NotoSans-Regular.ttf", kRegular, sizeof(kRegular));
  WriteFont("/app0/fonts/NotoSans-Bold.ttf", kBold, sizeof(kBold));

  g_context = new LoopContext();
  g_immediate = graphics->provider()->CreateImmediateDrawer();
  if (!g_immediate)
    return;
  g_immediate->SetPresenter(presenter);
  g_drawer = std::make_unique<rex::ui::ImGuiDrawer>(
      nullptr, 64,
      [game](ImFontAtlas* atlas) {
        for (const auto& path : skylanders::menu_draw::FindDefaultUiFontPaths()) {
          if (ImFont* font = atlas->AddFontFromFileTTF(path.c_str(), 18.0f)) {
            ImGui::GetIO().FontDefault = font;
            break;
          }
        }
        skylanders::SetGameFonts(giantsrecomp::LoadGameFonts(game));
        skylanders::AddPortalMenuFonts(atlas);
      },
      [](ImGuiStyle& style, rex::ui::Style&) { ImGui::StyleColorsDark(&style); });
  g_drawer->SetPresenterAndImmediateDrawer(presenter, g_immediate.get());

  skylanders::RegisterPortalMenu(g_drawer.get(), g_context, g_immediate.get());
  skylanders::UsePlayerPlaces();
  skylanders::KeepSkylanderOnWhileMenuOpen(true);
  skylanders::PauseGameWhileMenuOpen(true);
  skylanders::SetPortalMenuConfigPath(settings);
  skylanders::RegisterPlayerMenu(g_drawer.get(), g_context);
  auto pages = giantsrecomp::BuildSettingsPages([] {});
  for (auto& page : pages)
    std::erase_if(page.settings, [](const auto& s) { return !ForTheConsole(s); });
  // The internal resolution: the console's own, or twice it, not yet right
  // here. The renderer multiplies by whole numbers only.
  for (auto& page : pages)
    for (auto& setting : page.settings)
      if (setting.cvar == "resolution_scale") {
        setting.options = {{"1", "1x (720p)", "1x (720p)"},
                           {"2", "2x (1440p, sperimentale)", "2x (1440p, experimentell)"}};
        setting.help_en =
            "Experimental: 2x may draw the picture wrong. Takes effect after closing and "
            "starting the game again. To go back, choose 1x here.";
        setting.help_de = setting.help_en;
        setting.restart = true;
      }
  std::erase_if(pages, [](const auto& page) {
    return page.settings.empty() || page.en == "Advanced" || page.en == "Mods";
  });
  skylanders::RegisterSettingsMenu(g_drawer.get(), g_context, std::move(pages), settings);
  skylanders::SetControllerPicture(giantsrecomp::ControllerPictureLayout());

  giantsrecomp::StartPortalPromptWatch(runtime.memory());
  skylanders::SetGameBusyProvider([] { return giantsrecomp::PortalPromptActive(); });
  giantsrecomp::InstallToyPortraits(game);
  giantsrecomp::InstallGameText(game);
  giantsrecomp::InstallToyUpgrades(game);
  giantsrecomp::InstallToyHats(game);
  giantsrecomp::InstallControllerPicture(game);
  skylanders::ApplyGraphicsDefaults();
}

void PumpMenus() {
  if (!g_context)
    return;
  // With a real portal the figures are the real ones: no menu on the game's
  // own request.
  if (const bool real = RealPortalConnected(); real != g_real) {
    g_real = real;
    if (real) {
      g_auto_open = rex::cvar::GetFlagByName("portal_menu_auto_open") == "true";
      rex::cvar::SetFlagByName("portal_menu_auto_open", "false");
    } else if (g_auto_open) {
      rex::cvar::SetFlagByName("portal_menu_auto_open", "true");
    }
  }
  g_context->ExecutePendingFunctionsFromUIThread();
}

}  // namespace ps5
