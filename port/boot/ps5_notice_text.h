// The frame rate notice as a list of rectangles, apart from the drawing so that
// it can be looked at on a computer.
#pragma once

#include <cstdint>
#include <cstring>
#include <vector>

namespace ps5 {

struct NoticeRect {
  int32_t x, y;
  uint32_t width, height;
  float r, g, b;
};

// 5x7 letters, one row per byte, the left column in bit 4. Only the letters the
// notice uses.
inline const uint8_t* NoticeGlyph(char c) {
  struct Glyph {
    char c;
    uint8_t rows[7];
  };
  static constexpr Glyph kGlyphs[] = {
      {'0', {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E}},
      {'1', {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E}},
      {'3', {0x1E, 0x01, 0x01, 0x0E, 0x01, 0x01, 0x1E}},
      {'6', {0x06, 0x08, 0x10, 0x1E, 0x11, 0x11, 0x0E}},
      {'+', {0x00, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x00}},
      {'A', {0x0E, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}},
      {'C', {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E}},
      {'D', {0x1C, 0x12, 0x11, 0x11, 0x11, 0x12, 0x1C}},
      {'E', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x1F}},
      {'F', {0x1F, 0x10, 0x10, 0x1E, 0x10, 0x10, 0x10}},
      {'H', {0x11, 0x11, 0x11, 0x1F, 0x11, 0x11, 0x11}},
      {'I', {0x0E, 0x04, 0x04, 0x04, 0x04, 0x04, 0x0E}},
      {'L', {0x10, 0x10, 0x10, 0x10, 0x10, 0x10, 0x1F}},
      {'M', {0x11, 0x1B, 0x15, 0x15, 0x11, 0x11, 0x11}},
      {'N', {0x11, 0x11, 0x19, 0x15, 0x13, 0x11, 0x11}},
      {'Z', {0x1F, 0x01, 0x02, 0x04, 0x08, 0x10, 0x1F}},
      {':', {0x00, 0x04, 0x04, 0x00, 0x04, 0x04, 0x00}},
      {'O', {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}},
      {'P', {0x1E, 0x11, 0x11, 0x1E, 0x10, 0x10, 0x10}},
      {'R', {0x1E, 0x11, 0x11, 0x1E, 0x14, 0x12, 0x11}},
      {'S', {0x0F, 0x10, 0x10, 0x0E, 0x01, 0x01, 0x1E}},
      {'T', {0x1F, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04}},
      {'U', {0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E}},
  };
  for (const Glyph& glyph : kGlyphs)
    if (glyph.c == c)
      return glyph.rows;
  return nullptr;
}

// Lines at the top of the picture, in the middle: the rate now, and how to
// get the other one. Every rectangle lies inside width x height.
inline std::vector<NoticeRect> NoticeRects(uint32_t width, uint32_t height, bool at60) {
  constexpr int kLines = 4;
  const char* lines[kLines] = {at60 ? "60 FPS" : "30 FPS",
                               at60 ? "TOUCHPAD + R1 PER 30 FPS" : "TOUCHPAD + R1 PER 60 FPS",
                               "TIENI TOUCHPAD: PORTALE", "TOUCHPAD + L1: IMPOSTAZIONI"};
  // A letter takes 6 x 7 steps; the longest line is 27 letters and the box has
  // 4 steps of margin on each side.
  uint32_t step = height / 270;
  if (step > width / 160)
    step = width / 160;
  std::vector<NoticeRect> rects;
  if (!step)
    return rects;
  const uint32_t columns = uint32_t(std::strlen(lines[3])) * 6 - 1;
  const uint32_t box_width = (columns + 8) * step, box_height = (kLines * 10 - 3 + 8) * step;
  const int32_t left = int32_t((width - box_width) / 2), top = int32_t(height / 20);
  rects.push_back({left, top, box_width, box_height, 0.0f, 0.0f, 0.0f});
  for (int line = 0; line < kLines; ++line) {
    const uint32_t line_width = (uint32_t(std::strlen(lines[line])) * 6 - 1) * step;
    int32_t x = int32_t((width - line_width) / 2);
    const int32_t y = top + int32_t((4 + line * 10) * step);
    for (const char* c = lines[line]; *c; ++c, x += int32_t(6 * step)) {
      const uint8_t* rows = NoticeGlyph(*c);
      if (!rows)
        continue;
      for (int row = 0; row < 7; ++row)
        for (int column = 0; column < 5; ++column)
          if (rows[row] & (0x10 >> column))
            rects.push_back({x + int32_t(column * step), y + int32_t(row * step), step, step, 1.0f,
                             line ? 1.0f : 0.85f, line ? 1.0f : 0.1f});
    }
  }
  return rects;
}

}  // namespace ps5
