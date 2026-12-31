// Indexed 8-bit images and palettes: the 6-bit VGA DAC values the original
// programs, and their 8-bit RGB rendering.
#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "core/hd_canvas.h"

namespace oa {

// The original screen size (VESA 640x480x8).
inline constexpr int kScreenWidth = 640;
inline constexpr int kScreenHeight = 480;

struct Rgb {
  std::uint8_t r = 0;
  std::uint8_t g = 0;
  std::uint8_t b = 0;
  constexpr bool operator==(const Rgb&) const = default;
};

// 256 colours as 6-bit VGA DAC triplets (0..63), as the original keeps them
// (`GSystem+0x133` current DAC, `+0x433` target palette).
struct VgaPalette {
  std::array<std::uint8_t, 768> dac{};

  constexpr bool operator==(const VgaPalette&) const = default;
};

// 256 colours with 8-bit components.
struct Palette {
  std::array<Rgb, 256> colors{};

  // Returns the colours of `vga` scaled as `v * 255 / 63` (the scaling of
  // the exported PNGs, `tools/image.py`).
  static Palette from_vga(const VgaPalette& vga);
};

// An indexed-colour image, row-major, one byte per pixel.
class Image8 {
 public:
  Image8() = default;
  Image8(int width, int height, std::uint8_t fill = 0);

  int width() const { return width_; }
  int height() const { return height_; }
  std::span<std::uint8_t> pixels() { return pixels_; }
  std::span<const std::uint8_t> pixels() const { return pixels_; }
  std::span<std::uint8_t> row(int y) {
    return std::span(pixels_).subspan(index(0, y), static_cast<std::size_t>(width_));
  }
  std::span<const std::uint8_t> row(int y) const {
    return std::span(pixels_).subspan(index(0, y), static_cast<std::size_t>(width_));
  }

  std::uint8_t at(int x, int y) const { return pixels_[index(x, y)]; }
  // Sets a pixel, and its block of the HD twin.
  void set(int x, int y, std::uint8_t c) {
    pixels_[index(x, y)] = c;
    if (HdCanvas* twin = hd()) {
      twin->fill_block(x, y, c);
    }
  }
  // Sets a pixel of the 8-bit image only: the caller draws the twin.
  void set_lo(int x, int y, std::uint8_t c) { pixels_[index(x, y)] = c; }
  // Copies pixel (sx, sy) of `from`, with its block of the twin.
  void copy_pixel(int x, int y, const Image8& from, int sx, int sy) {
    const std::uint8_t c = from.at(sx, sy);
    HdCanvas* twin = hd();
    if (twin != nullptr && from.hd_canvas() != nullptr) {
      set_lo(x, y, c);
      twin->copy_block(x, y, *from.hd_canvas(), sx, sy);
    } else {
      set(x, y, c);
    }
  }
  bool contains(int x, int y) const { return x >= 0 && y >= 0 && x < width_ && y < height_; }

  void fill(std::uint8_t c);

  // The HD twin (`core/hd_canvas.h`), none unless enabled. A copy of an
  // image has none; a moved image keeps its own.
  void enable_hd() { twin_.canvas = std::make_unique<HdCanvas>(width_, height_); }
  HdCanvas* hd_canvas() { return twin_.canvas.get(); }
  const HdCanvas* hd_canvas() const { return twin_.canvas.get(); }
  // The twin to draw in: none while a film plays.
  HdCanvas* hd() { return twin_.canvas && !twin_.canvas->film() ? twin_.canvas.get() : nullptr; }

 private:
  struct Twin {
    std::unique_ptr<HdCanvas> canvas;

    Twin() = default;
    ~Twin() = default;
    Twin(const Twin& /*other*/) {}
    Twin& operator=(const Twin& other) {
      if (this != &other) {
        canvas.reset();
      }
      return *this;
    }
    Twin(Twin&&) = default;
    Twin& operator=(Twin&&) = default;
  };

  std::size_t index(int x, int y) const {
    return static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) + static_cast<std::size_t>(x);
  }

  int width_ = 0;
  int height_ = 0;
  std::vector<std::uint8_t> pixels_;
  Twin twin_;
};

}  // namespace oa
