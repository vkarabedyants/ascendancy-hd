#include "core/hd_canvas.h"

#include <algorithm>

#include "core/image.h"
#include "core/parallel.h"

namespace oa {

HdCanvas::HdCanvas(int width, int height)
    : width_(width * kHdScale),
      height_(height * kHdScale),
      pixels_(static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_)),
      palette_(std::make_shared<VgaPalette>()) {
  set_palette(*palette_);
  touch(0, 0, width - 1, height - 1);
}

void HdCanvas::set_palette(const VgaPalette& palette) {
  *palette_ = palette;
  const Palette rgb = Palette::from_vga(palette);
  for (std::size_t i = 0; i < colors_.size(); ++i) {
    const Rgb c = rgb.colors[i];
    colors_[i] =
        (static_cast<std::uint32_t>(i) << 24) | (std::uint32_t{c.r} << 16) | (std::uint32_t{c.g} << 8) | c.b;
  }
}

void HdCanvas::set_film(bool film) {
  film_ = film;
  film_shown_ = false;
  // The palette on both ways: a film's pictures are shown through a grey one.
  VgaPalette palette{};
  if (film) {
    palette.dac.fill(63);
  }
  set_palette(palette);
  std::ranges::fill(pixels_, 0U);
  touch(0, 0, width_ / kHdScale - 1, height_ / kHdScale - 1);
}

void HdCanvas::set_film_target(const VgaPalette& target, int text_first) {
  film_target_ = std::make_shared<VgaPalette>(target);
  film_text_ = std::clamp(text_first, 0, 256);
  film_shown_ = true;
}

VgaPalette HdCanvas::shown_dac(const VgaPalette& dac) const {
  if (!film_) {
    return dac;
  }
  const auto level = [&](std::size_t first, std::size_t last) {
    int now = 0;
    int full = 0;
    for (std::size_t i = first * 3; i < last * 3; ++i) {
      const int t = film_target_->dac[i];
      now += dac.dac[i] * t;
      full += t * t;
    }
    return static_cast<std::uint8_t>(full == 0 ? 0 : std::min(63, (now * 63 + full / 2) / full));
  };
  VgaPalette out = palette();
  const auto text = static_cast<std::size_t>(film_text_);
  const std::uint8_t picture = level(0, text);
  const std::uint8_t words = level(text, 256);
  std::fill_n(out.dac.begin(), 3, picture);
  std::fill_n(out.dac.begin() + 3, 3, words);
  return out;
}

void hd_through_dac(const HdCanvas& canvas, const VgaPalette& dac, int y0, int y1, std::uint32_t* out) {
  const auto w = static_cast<std::size_t>(canvas.width());
  if (dac == canvas.palette()) {
    std::copy(canvas.row(y0), canvas.row(y0) + static_cast<std::size_t>(y1 - y0) * w, out);
    return;
  }
  // Per entry and component: a gain (8.8) where the DAC is darker than the
  // palette, an offset where it is lighter.
  struct Fade {
    std::array<std::uint32_t, 3> gain;
    std::array<std::uint32_t, 3> add;
  };
  std::array<Fade, 256> fades{};
  const Palette to = Palette::from_vga(dac);
  const Palette from = Palette::from_vga(canvas.palette());
  for (std::size_t i = 0; i < fades.size(); ++i) {
    const std::array<int, 3> t = {to.colors[i].r, to.colors[i].g, to.colors[i].b};
    const std::array<int, 3> f = {from.colors[i].r, from.colors[i].g, from.colors[i].b};
    for (std::size_t k = 0; k < 3; ++k) {
      fades[i].gain[k] = f[k] == 0 ? 256U : static_cast<std::uint32_t>(std::min(256, t[k] * 256 / f[k]));
      fades[i].add[k] = static_cast<std::uint32_t>(std::max(0, t[k] - f[k]));
    }
  }
  constexpr int kBand = 64;
  parallel_for((y1 - y0 + kBand - 1) / kBand, [&](int band) {
    for (int y = y0 + band * kBand; y < std::min(y1, y0 + (band + 1) * kBand); ++y) {
      const std::uint32_t* s = canvas.row(y);
      std::uint32_t* d = out + static_cast<std::size_t>(y - y0) * w;
      for (std::size_t x = 0; x < w; ++x) {
        const std::uint32_t v = s[x];
        const Fade& f = fades[v >> 24];
        const std::uint32_t r = std::min(255U, ((((v >> 16) & 255U) * f.gain[0]) >> 8) + f.add[0]);
        const std::uint32_t g = std::min(255U, ((((v >> 8) & 255U) * f.gain[1]) >> 8) + f.add[1]);
        const std::uint32_t b = std::min(255U, (((v & 255U) * f.gain[2]) >> 8) + f.add[2]);
        d[x] = (r << 16) | (g << 8) | b;
      }
    }
  });
}

}  // namespace oa
