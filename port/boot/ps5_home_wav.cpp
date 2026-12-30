// SPDX-License-Identifier: GPL-3.0-or-later
#include "ps5_home.h"

#include "at9.h"
#include "at9_internal.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <exception>
#include <system_error>
#include <vector>

namespace ps5 {

std::string WavToSnd0(const std::filesystem::path& wav, const std::filesystem::path& snd0) {
  std::vector<uint8_t> bytes;
  if (FILE* file = std::fopen(wav.c_str(), "rb")) {
    uint8_t piece[1 << 14];
    for (size_t n; (n = std::fread(piece, 1, sizeof(piece), file)) > 0;)
      bytes.insert(bytes.end(), piece, piece + n);
    std::fclose(file);
  }
  auto le = [&](size_t at, int n) {
    uint32_t v = 0;
    for (int i = n; i-- > 0;)
      v = v << 8 | bytes[at + i];
    return v;
  };
  if (bytes.size() < 44 || std::memcmp(bytes.data(), "RIFF", 4) != 0 ||
      std::memcmp(bytes.data() + 8, "WAVE", 4) != 0)
    return "musica: file WAV non valido";
  int channels = 0, rate = 0, bits = 0;
  std::vector<double> left, right;
  for (size_t at = 12; at + 8 <= bytes.size();) {
    const size_t size = le(at + 4, 4), body = at + 8;
    if (size > bytes.size() - body)
      break;
    if (std::memcmp(&bytes[at], "fmt ", 4) == 0 && size >= 16) {
      channels = int(le(body + 2, 2));
      rate = int(le(body + 4, 4));
      bits = int(le(body + 14, 2));
    } else if (std::memcmp(&bytes[at], "data", 4) == 0 && bits == 16 && channels >= 1) {
      // At most 60 seconds: well under the 2 MiB the home screen takes.
      const size_t frames = std::min<size_t>(size / (2 * channels), size_t(rate) * 60);
      left.resize(frames);
      right.resize(frames);
      for (size_t i = 0; i < frames; ++i) {
        const size_t frame = body + 2 * channels * i;
        left[i] = int16_t(le(frame, 2)) / 32768.0;
        right[i] = channels > 1 ? int16_t(le(frame + 2, 2)) / 32768.0 : left[i];
      }
    }
    at = body + size + (size & 1);
  }
  if (left.empty() || rate != 48000)  // the disc's title track is 48 kHz
    return "musica: file WAV non valido";
  // Quiet, as the home screen's music is: an average of about -28 dB.
  double sum = 0;
  for (size_t i = 0; i < left.size(); ++i)
    sum += left[i] * left[i] + right[i] * right[i];
  const double rms = std::sqrt(sum / double(2 * left.size()));
  const double gain = rms > 0 ? std::min(std::pow(10.0, -28.0 / 20.0) / rms, 1.0) : 1.0;
  for (size_t i = 0; i < left.size(); ++i) {
    left[i] *= gain;
    right[i] *= gain;
  }
  std::vector<uint8_t> out;
  try {
    constexpr int kBitrate = 192;
    const auto data = at9::detail::encode_atrac9(left, right, kBitrate, 0);
    out = at9::detail::build_at9(kBitrate, uint32_t(left.size()), data, true);
  } catch (const std::exception& e) {
    return std::string("musica: ") + e.what();
  }
  std::error_code error;
  std::filesystem::create_directories(snd0.parent_path(), error);
  const std::filesystem::path part = snd0.string() + ".part";
  FILE* file = std::fopen(part.c_str(), "wb");
  bool ok = file && std::fwrite(out.data(), 1, out.size(), file) == out.size();
  if (file)
    ok = std::fclose(file) == 0 && ok;
  if (ok)
    std::filesystem::rename(part, snd0, error);
  if (!ok || error) {
    std::filesystem::remove(part, error);
    return "musica: non riesco a scrivere snd0.at9";
  }
  return "";
}

}  // namespace ps5
