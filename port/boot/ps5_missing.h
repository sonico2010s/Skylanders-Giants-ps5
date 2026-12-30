// A message on the screen while the game's files are not in the game folder.
#pragma once

namespace rex::ui {
class GraphicsProvider;
class Presenter;
}

namespace ps5 {

// On the thread that paints, before the runtime is set up. Returns when the
// player presses Cross or Circle; false when there is no picture to draw on.
bool ShowMissingGame(rex::ui::GraphicsProvider& provider, rex::ui::Presenter& presenter);

}  // namespace ps5
