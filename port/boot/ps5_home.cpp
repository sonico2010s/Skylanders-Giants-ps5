// SPDX-License-Identifier: GPL-3.0-or-later
#include "ps5_home.h"

#include "portal_rex/title_music.h"

#include <system_error>

namespace ps5 {

std::string MakeHomeMusic(const std::filesystem::path& game, const std::filesystem::path& title) {
  const std::filesystem::path snd0 = title / "sce_sys" / "snd0.at9";
  std::error_code error;
  if (std::filesystem::exists(snd0, error))
    return "";  // the player's own, or made before
  const std::filesystem::path wav = title / "title_music.wav";
  // The track the title screen streams (giantsrecomp_app.h).
  if (!skylanders::WriteTitleMusic(game, {{"level/title.arc", "0x6986a413.wav.hz"}}, wav))
    return "musica: traccia del titolo non trovata sul disco";
  std::string problem = WavToSnd0(wav, snd0);
  std::filesystem::remove(wav, error);
  return problem;
}

}  // namespace ps5
