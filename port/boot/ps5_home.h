// The home screen's music and icon, made on the console from the player's own
// disc: the title screen's track, and the picture default.xex carries.
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>

namespace ps5 {

// Writes <title>/sce_sys/snd0.at9 from the disc's files in `game`, unless there
// is one already. Returns an empty string, or why there is none.
std::string MakeHomeMusic(const std::filesystem::path& game, const std::filesystem::path& title);

// Writes <title>/sce_sys/icon0.png (512x512) from the game's XDBF resource,
// unless there is an icon of the player's own. Empty, or why there is none.
std::string MakeHomeIcon(const uint8_t* xdbf, size_t size, const std::filesystem::path& title);

// The same from a 16-bit PCM WAV; apart so that it can be tried on a PC.
std::string WavToSnd0(const std::filesystem::path& wav, const std::filesystem::path& snd0);

}  // namespace ps5
