// The drawing functions (`gfx/vfx.h`, `gfx/vfx_poly.h`) on the HD twin of
// the screen: the same picture in the same place, from the HD art, with
// smooth lines and outlines. Positions and clip boxes are in screen pixels.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>

#include "assets/fnt.h"
#include "assets/pal.h"
#include "assets/shp.h"
#include "core/hd_canvas.h"
#include "core/image.h"

namespace oa {

// The clip box of a draw, in screen pixels, inclusive, within the screen.
using HdClip = HdCanvas::Rect;

struct HdPoint {
  float x = 0;
  float y = 0;
};

void hd_wipe(HdCanvas& hd, const HdClip& clip, std::uint8_t color);
// Replaces the colours in `clip` through `table`.
void hd_translate(HdCanvas& hd, const HdClip& clip, const HazeTable& table);
// The line between the screen pixels (x0, y0) and (x1, y1): as thick as the
// original's when level or upright, finer and smooth otherwise.
void hd_line(HdCanvas& hd, const HdClip& clip, int x0, int y0, int x1, int y1, std::uint8_t color);
// A line of a 3D view as the twin has it: fine, its ends between the screen's
// pixels, and its look changing on the way.
struct HdFarLine {
  struct Look {
    std::array<float, 3> colour{};  // 0..255
    float cover = 1;
  };
  static constexpr std::size_t kLooks = 17;
  HdPoint a;
  HdPoint b;
  float half = 0.8F;  // half its width, in twin pixels
  std::array<Look, kLooks> looks{};  // from `a` to `b`, evenly on the screen
};
void hd_far_line(HdCanvas& hd, const HdClip& clip, const HdFarLine& line, std::uint8_t color);
void hd_dot(HdCanvas& hd, const HdClip& clip, int x, int y, std::uint8_t color);
void hd_ellipse(HdCanvas& hd, const HdClip& clip, int x, int y, int rx, int ry, bool filled, std::uint8_t color);

// `shape` with its hotspot at screen pixel (x, y), through `table` if any.
void hd_shape(HdCanvas& hd, const HdClip& clip, const Shape& shape, int x, int y, const HazeTable* table);
// The same scaled about its hotspot.
void hd_shape_scaled(HdCanvas& hd, const HdClip& clip, const Shape& shape, float x, float y, float scale_x,
                     float scale_y, const HazeTable* table);

// The character `c` with its cell's corner at (x, y).
void hd_character(HdCanvas& hd, const HdClip& clip, const HdFont& font, int width, int x, int y, std::uint8_t c,
                  std::uint8_t ink);

// The convex polygon of corners `v` (screen pixels): filled with `color`,
// or its colours replaced through `table`.
void hd_polygon(HdCanvas& hd, const HdClip& clip, std::span<const HdPoint> v, std::uint8_t color,
                const HazeTable* table);

// Gives the full-screen picture `image` (a GIF, of name `file`, made for
// `palette`) its HD twin, from the pack when it has it. Nothing without a
// pack.
void hd_picture(Image8& image, std::string_view file, const VgaPalette& palette);

}  // namespace oa
