#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>

namespace ps5 {

// What RecompTrophy (which makes PS5 trophies of a port's achievements) reads.
// It takes achievement ids 1 to 127 only, and Giants numbers its own from 200,
// so it is given its own copy with them numbered from 1:
//   UserData/giants/game/default.xex             a small executable holding
//                                                only the achievement table
//   UserData/trophies/achievements/<id>.toml     the ones earned
// `xdbf` is the game's achievement resource.
bool StartTrophies(const std::filesystem::path& title, uint32_t title_id, const uint8_t* xdbf,
                   size_t size);

// Brings the earned list up to date; cheap, for the main loop.
void UpdateTrophies();

}  // namespace ps5
