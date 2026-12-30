// SPDX-License-Identifier: GPL-3.0-or-later
#include "ps5_home.h"

#include "portal/enlarge_picture.h"

#include <rex/system/util/xdbf_utils.h>

#define STB_IMAGE_STATIC
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#include <stb_image.h>

#include <algorithm>
#include <cstdio>
#include <system_error>
#include <vector>

namespace ps5 {
namespace {

using Bytes = std::vector<uint8_t>;

void Put32(Bytes& out, uint32_t v) {
  for (int shift = 24; shift >= 0; shift -= 8)
    out.push_back(uint8_t(v >> shift));
}

void Chunk(Bytes& png, const char* name, const Bytes& body) {
  Put32(png, uint32_t(body.size()));
  const size_t from = png.size();
  png.insert(png.end(), name, name + 4);
  png.insert(png.end(), body.begin(), body.end());
  uint32_t crc = 0xFFFFFFFFu;
  for (size_t i = from; i < png.size(); ++i) {
    crc ^= png[i];
    for (int bit = 0; bit < 8; ++bit)
      crc = crc >> 1 ^ (0xEDB88320u & (0u - (crc & 1)));
  }
  Put32(png, ~crc);
}

// An RGBA PNG with the pixels stored as they are: no compressor needed.
Bytes Png(int width, int height, const Bytes& rgba) {
  Bytes raw;
  for (int y = 0; y < height; ++y) {
    raw.push_back(0);  // no filter
    raw.insert(raw.end(), rgba.begin() + size_t(y) * width * 4,
               rgba.begin() + size_t(y + 1) * width * 4);
  }
  Bytes data{0x78, 0x01};
  uint32_t a = 1, b = 0;
  for (size_t at = 0; at < raw.size();) {
    const size_t n = std::min<size_t>(raw.size() - at, 65535);
    data.push_back(at + n == raw.size());
    data.insert(data.end(), {uint8_t(n), uint8_t(n >> 8), uint8_t(~n), uint8_t(~n >> 8)});
    for (size_t i = 0; i < n; ++i) {
      data.push_back(raw[at + i]);
      a = (a + raw[at + i]) % 65521;
      b = (b + a) % 65521;
    }
    at += n;
  }
  Put32(data, b << 16 | a);
  Bytes header;
  Put32(header, uint32_t(width));
  Put32(header, uint32_t(height));
  header.insert(header.end(), {8, 6, 0, 0, 0});
  Bytes png{0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
  Chunk(png, "IHDR", header);
  Chunk(png, "IDAT", data);
  Chunk(png, "IEND", {});
  return png;
}

}  // namespace

std::string MakeHomeIcon(const uint8_t* xdbf, size_t size, const std::filesystem::path& title) {
  const std::filesystem::path icon = title / "sce_sys" / "icon0.png";
  std::error_code error;
  // The port's placeholder (probe/sce_sys/icon0.png, 12849 bytes) is replaced;
  // any other icon is the player's and stays.
  const auto old = std::filesystem::file_size(icon, error);
  if (!error && old != 12849)
    return "";
  const rex::system::util::XdbfGameData data(xdbf, size);
  if (!data.is_valid())
    return "icona: dati del gioco non validi";
  const auto picture = data.icon();
  if (!picture)
    return "icona: immagine non trovata in default.xex";
  int width = 0, height = 0, channels = 0;
  unsigned char* pixels =
      stbi_load_from_memory(picture.buffer, int(picture.size), &width, &height, &channels, 4);
  if (!pixels)
    return "icona: immagine non leggibile";
  Bytes rgba(pixels, pixels + size_t(width) * height * 4);
  stbi_image_free(pixels);
  // 64 -> 256 -> 512, along the edges of the picture.
  while (width < 512) {
    const int factor = std::min(512 / width, 4);
    if (factor < 2)
      break;
    rgba = skylanders::portal::EnlargePicture(rgba, width, height, factor);
    if (rgba.empty())
      return "icona: non riesco a ingrandirla";
    width *= factor;
    height *= factor;
  }
  const Bytes png = Png(width, height, rgba);
  std::filesystem::create_directories(icon.parent_path(), error);
  const std::filesystem::path part = icon.string() + ".part";
  FILE* file = std::fopen(part.c_str(), "wb");
  bool ok = file && std::fwrite(png.data(), 1, png.size(), file) == png.size();
  if (file)
    ok = std::fclose(file) == 0 && ok;
  if (ok)
    std::filesystem::rename(part, icon, error);
  if (!ok || error)
    return "icona: non riesco a scrivere icon0.png";
  return "";
}

}  // namespace ps5
