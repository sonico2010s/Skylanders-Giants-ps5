#include "ps5_missing.h"

#include "ps5_menu.h"
#include "ps5_pad.h"

#include <rex/ui/graphics_provider.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/imgui_drawer.h>
#include <rex/ui/immediate_drawer.h>
#include <rex/ui/presenter.h>

#include <imgui.h>

#include <chrono>
#include <thread>
#include <vector>

namespace ps5 {
namespace {

class MissingDialog final : public rex::ui::ImGuiDialog {
 public:
  explicit MissingDialog(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    const float scale = io.DisplaySize.y / 1080.0f;
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::Begin("##missing", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
    // Text 36 pixels high on a 1080 line picture, the same in every frame.
    ImGui::PushFont(nullptr, 36.0f * scale);
    const float margin = 140.0f * scale;
    ImGui::SetCursorPos(ImVec2(margin, margin));
    ImGui::BeginGroup();
    ImGui::PushTextWrapPos(io.DisplaySize.x - margin);
    ImGui::TextUnformatted("SKYLANDERS GIANTS");
    ImGui::Dummy(ImVec2(0, 40.0f * scale));
    ImGui::TextUnformatted("Mancano i file del gioco.");
    ImGui::Dummy(ImVec2(0, 20.0f * scale));
    ImGui::TextUnformatted(
        "Estrai sul PC la ISO del tuo disco e copia tutto il contenuto nella "
        "cartella game di questo gioco, con default.xex direttamente dentro:");
    ImGui::Dummy(ImVec2(0, 20.0f * scale));
    ImGui::TextUnformatted("/data/homebrew/SGPS00002/game/default.xex");
    ImGui::Dummy(ImVec2(0, 40.0f * scale));
    ImGui::TextUnformatted("Croce: chiudi");
    ImGui::PopTextWrapPos();
    ImGui::EndGroup();
    ImGui::PopFont();
    ImGui::End();
  }
};

}  // namespace

bool ShowMissingGame(rex::ui::GraphicsProvider& provider, rex::ui::Presenter& presenter) {
  using namespace rex::input;
  auto immediate = provider.CreateImmediateDrawer();
  if (!immediate)
    return false;
  immediate->SetPresenter(&presenter);
  auto drawer = std::make_unique<rex::ui::ImGuiDrawer>(
      nullptr, 64,
      [](ImFontAtlas* atlas) {
        size_t size = 0;
        const unsigned char* font = MenuFont(size);
        ImFontConfig config;
        config.FontDataOwnedByAtlas = false;
        if (ImFont* loaded = atlas->AddFontFromMemoryTTF(const_cast<unsigned char*>(font),
                                                         int(size), 48.0f, &config))
          ImGui::GetIO().FontDefault = loaded;
      },
      [](ImGuiStyle& style, rex::ui::Style&) { ImGui::StyleColorsDark(&style); });
  drawer->SetPresenterAndImmediateDrawer(&presenter, immediate.get());
  auto dialog = std::make_unique<MissingDialog>(drawer.get());

  PadDriver pad;
  pad.Setup();
  std::vector<DeviceInfo> devices;
  pad.EnumerateDevices(devices);
  uint16_t held = 0xFFFF;  // what is down at the start does not count
  for (;;) {
    presenter.PaintFromUIThread(true);
    std::this_thread::sleep_for(std::chrono::milliseconds(16));
    X_INPUT_STATE state = {};
    if (!devices.empty())
      pad.GetDeviceState(devices[0].id, &state);
    const uint16_t now = state.gamepad.buttons;
    if (now & ~held & (X_INPUT_GAMEPAD_A | X_INPUT_GAMEPAD_B))
      return true;
    held = now;
  }
}

}  // namespace ps5
