// The PC port's own menus on the console: the portal menu with its figures in
// /data/sky and the settings pages, drawn over the game.
#pragma once

#include <rex/input/input_driver.h>
#include <rex/system/interfaces/input.h>

#include <cstddef>
#include <filesystem>
#include <memory>

namespace rex {
class Runtime;
namespace ui {
class Presenter;
}
}  // namespace rex

namespace ps5 {

// First thing in the program, before any thread: the folder the figure files
// are in, /data/sky when the title may reach it.
void ChooseFiguresDir(void (*say)(const char* line));

// The menus' font, for the installation screen too.
const unsigned char* MenuFont(size_t& size);

// The input system, with no controller yet.
std::unique_ptr<rex::system::IInputSystem> CreateMenuInput();

// The controller driver as the menus need it: they see its buttons first.
std::unique_ptr<rex::input::InputDriver> WrapForMenus(std::unique_ptr<rex::input::InputDriver> pad);

// The portal the game talks to and the menus, after the game is loaded and
// before it starts. On the thread that paints.
void StartMenus(rex::Runtime& runtime, rex::ui::Presenter* presenter,
                const std::filesystem::path& game, const std::filesystem::path& settings);

// Once per turn of the painting loop.
void PumpMenus();

}  // namespace ps5
