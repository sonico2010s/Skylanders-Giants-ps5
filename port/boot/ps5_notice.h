// The frame rate notice drawn over the game: at the start and after every
// change with touchpad + R1.
#pragma once

#include <rex/ui/ui_drawer.h>

#include <chrono>

namespace rex::ui {
class Presenter;
}

namespace ps5 {

class FrameRateNotice final : public rex::ui::UIDrawer {
 public:
  // From the thread that paints, before each paint. `started` once the game
  // has drawn its first picture.
  void Update(rex::ui::Presenter& presenter, bool started);
  void Draw(rex::ui::UIDrawContext& context) override;

 private:
  rex::ui::Presenter* presenter_ = nullptr;
  bool at60_ = true;
  bool announced_ = false;
  bool shown_ = false;
  std::chrono::steady_clock::time_point until_;
};

}  // namespace ps5
