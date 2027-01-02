// The HD twin of the game's 640x480 screen: `kHdScale` x `kHdScale` pixels
// for each of its pixels, in true colour. The game's logic, its mouse
// targets and its tests only ever read the 8-bit screen; the twin is what
// the player sees. Every drawing function draws in both.
//
// A twin pixel is 0xIIRRGGBB: the colour, and the palette index it stands
// for, through which the game's colour tables (race colours, haze) and its
// palette fades apply to true-colour art.
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace oa {

struct HdLight;
struct VgaPalette;

// Twin pixels per screen pixel, on each axis.
inline constexpr int kHdScale = 4;

// 256 palette colours as twin pixels (0xIIRRGGBB, II the index).
using HdColors = std::array<std::uint32_t, 256>;

class HdCanvas {
 public:
  // A rectangle of screen pixels, inclusive; empty when x1 < x0.
  struct Rect {
    int x0 = 1 << 20;
    int y0 = 1 << 20;
    int x1 = -1;
    int y1 = -1;
    bool empty() const { return x1 < x0 || y1 < y0; }
  };

  // The twin of a `width` x `height` image, black.
  HdCanvas(int width, int height);

  // Its size, in twin pixels.
  int width() const { return width_; }
  int height() const { return height_; }
  std::uint32_t* row(int y) {
    return pixels_.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(width_);
  }
  const std::uint32_t* row(int y) const {
    return pixels_.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(width_);
  }

  // The palette the twin's colours are made of: the target of the fades,
  // not the DAC on its way there.
  void set_palette(const VgaPalette& palette);
  const VgaPalette& palette() const { return *palette_; }
  const HdColors& colors() const { return colors_; }

  // Fills the block of screen pixel (x, y) with palette colour `c`.
  void fill_block(int x, int y, std::uint8_t c) {
    const std::uint32_t v = colors_[c];
    std::uint32_t* p = row(y * kHdScale) + static_cast<std::ptrdiff_t>(x) * kHdScale;
    for (int j = 0; j < kHdScale; ++j, p += width_) {
      std::fill_n(p, kHdScale, v);
    }
    touch(x, y, x, y);
  }
  // Copies the block of (sx, sy) of `from` to (x, y).
  void copy_block(int x, int y, const HdCanvas& from, int sx, int sy) {
    for (int j = 0; j < kHdScale; ++j) {
      const std::uint32_t* s = from.row(sy * kHdScale + j) + static_cast<std::ptrdiff_t>(sx) * kHdScale;
      const std::array<std::uint32_t, kHdScale> line = {s[0], s[1], s[2], s[3]};
      std::copy(line.begin(), line.end(), row(y * kHdScale + j) + static_cast<std::ptrdiff_t>(x) * kHdScale);
    }
    touch(x, y, x, y);
  }

  // The screen pixels changed since `take_dirty`, as their bounding box.
  void touch(int x0, int y0, int x1, int y1) {
    dirty_.x0 = std::min(dirty_.x0, x0);
    dirty_.y0 = std::min(dirty_.y0, y0);
    dirty_.x1 = std::max(dirty_.x1, x1);
    dirty_.y1 = std::max(dirty_.y1, y1);
  }
  Rect take_dirty() {
    const Rect r = dirty_;
    dirty_ = Rect{};
    return r;
  }

  // How far the frame of the effect drawn next is on its way to the
  // following one, in the game's ticks: the explosions have pictures between
  // the original's frames (`HdStore`).
  void set_moment(int ticks) { moment_ = ticks; }
  int moment() const { return moment_; }

  // The light on the scaled pictures drawn next (`HdLit`); null: as painted.
  void set_light(const HdLight* light) { light_ = light; }
  const HdLight* light() const { return light_; }

  // A film is playing: its frames change the palette as they go. The twin is
  // not drawn by the screen's functions; it holds the HD pictures of the
  // film's frames when there are some (`film_target`), else the 8-bit screen
  // is shown.
  void set_film(bool film);
  bool film() const { return film_; }
  // The twin's pixels are now those of a film's frame as it looks with the
  // palette `target` (its entries from `text_first` on: the subtitles'). Its
  // pixels have index 0, the subtitles' pixels index 1.
  void set_film_target(const VgaPalette& target, int text_first);
  // Whether to show the twin: always but in a film without HD pictures.
  bool shown() const { return !film_ || film_shown_; }
  // The DAC to show the twin with for the screen's `dac`: in a film, the
  // brightness of its palette on its way to the target.
  VgaPalette shown_dac(const VgaPalette& dac) const;

 private:
  int width_ = 0;
  int height_ = 0;
  std::vector<std::uint32_t> pixels_;
  std::shared_ptr<VgaPalette> palette_;
  HdColors colors_{};
  Rect dirty_;
  int moment_ = 0;
  const HdLight* light_ = nullptr;
  bool film_ = false;
  bool film_shown_ = false;
  std::shared_ptr<VgaPalette> film_target_;
  int film_text_ = 256;
};

// Writes to `out` (rows of `width` pixels) the twin's rows `y0..y1-1` as
// they show with `dac` programmed: each colour scaled as its palette entry
// is (a fade under way), untouched when the DAC is the twin's palette.
void hd_through_dac(const HdCanvas& canvas, const VgaPalette& dac, int y0, int y1, std::uint32_t* out);

}  // namespace oa
