#include "gfx/hd_draw.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>
#include <memory>
#include <optional>
#include <vector>

#include "assets/hd_store.h"
#include "core/parallel.h"
#include "gfx/hd_globe.h"
#include "gfx/hd_light.h"

namespace oa {

namespace {

constexpr int K = kHdScale;
// The twin coordinate of the middle of a screen pixel's block, from its
// first twin pixel's middle.
constexpr float kMiddle = (K - 1) / 2.0F;
// The half thickness of slanted lines and outlines, in twin pixels.
constexpr float kLineHalf = 1.25F;
// Draws of more twin pixels than this are shared between threads.
constexpr int kParallelArea = 60'000;
constexpr int kBand = 32;

// A clip box in twin pixels, the ends excluded.
struct Box {
  int x0;
  int y0;
  int x1;
  int y1;

  bool empty() const { return x1 <= x0 || y1 <= y0; }
  Box cut(const Box& o) const {
    return {std::max(x0, o.x0), std::max(y0, o.y0), std::min(x1, o.x1), std::min(y1, o.y1)};
  }
};

Box twin_box(const HdClip& c) { return {c.x0 * K, c.y0 * K, (c.x1 + 1) * K, (c.y1 + 1) * K}; }

void touch(HdCanvas& hd, const Box& b) {
  if (!b.empty()) {
    hd.touch(b.x0 / K, b.y0 / K, (b.x1 - 1) / K, (b.y1 - 1) / K);
  }
}

// Calls `row(y)` for the rows of `b`, on several threads when it is large.
template <typename Row>
void for_rows(const Box& b, Row row) {
  if (b.empty()) {
    return;
  }
  if ((b.x1 - b.x0) * (b.y1 - b.y0) < kParallelArea) {
    for (int y = b.y0; y < b.y1; ++y) {
      row(y);
    }
    return;
  }
  parallel_for((b.y1 - b.y0 + kBand - 1) / kBand, [&](int band) {
    for (int y = b.y0 + band * kBand; y < std::min(b.y1, b.y0 + (band + 1) * kBand); ++y) {
      row(y);
    }
  });
}

// `a` with `t` / 256 of `b`; the index of the stronger.
std::uint32_t mix(std::uint32_t a, std::uint32_t b, std::uint32_t t) {
  const std::uint32_t rb = (((a & 0xff00ffU) * (256 - t) + (b & 0xff00ffU) * t) >> 8) & 0xff00ffU;
  const std::uint32_t g = (((a & 0xff00U) * (256 - t) + (b & 0xff00U) * t) >> 8) & 0xff00U;
  return ((t >= 128 ? b : a) & 0xff000000U) | rb | g;
}

void blend(std::uint32_t& d, std::uint32_t c, float cover) {
  if (cover >= 1.0F) {
    d = c;
  } else if (cover > 0.0F) {
    d = mix(d, c, static_cast<std::uint32_t>(cover * 256.0F));
  }
}

// A colour table for true colour. The game's tables blend the palette with
// a colour, or replace a few of its entries: per component the closest
// gain is found, and a colour near palette entry i goes to
// table[i] + gain * (its difference from entry i).
class Recolour {
 public:
  Recolour(const HdColors& colors, const HazeTable& table) {
    int same = 0;
    for (std::size_t i = 0; i < 256; ++i) {
      from_[i] = colors[i];
      to_[i] = colors[table[i]];
      same += table[i] == i ? 1 : 0;
    }
    if (same >= 128) {
      return;
    }
    for (std::size_t k = 0; k < 3; ++k) {
      const unsigned s = shift(k);
      double sx = 0;
      double sy = 0;
      double sxx = 0;
      double sxy = 0;
      for (std::size_t i = 0; i < 256; ++i) {
        const double x = (from_[i] >> s) & 255U;
        const double y = (to_[i] >> s) & 255U;
        sx += x;
        sy += y;
        sxx += x * x;
        sxy += x * y;
      }
      const double v = 256 * sxx - sx * sx;
      gain_[k] = v <= 0 ? 0 : static_cast<int>(std::clamp((256 * sxy - sx * sy) / v, 0.0, 1.0) * 256);
    }
  }

  std::uint32_t operator()(std::uint32_t c) const {
    const std::size_t i = c >> 24;
    const std::uint32_t from = from_[i];
    const std::uint32_t to = to_[i];
    std::uint32_t out = to & 0xff000000U;
    for (std::size_t k = 0; k < 3; ++k) {
      const unsigned s = shift(k);
      const int d = static_cast<int>((c >> s) & 255U) - static_cast<int>((from >> s) & 255U);
      const int v = static_cast<int>((to >> s) & 255U) + ((d * gain_[k]) >> 8);
      out |= static_cast<std::uint32_t>(std::clamp(v, 0, 255)) << s;
    }
    return out;
  }
  // The colour of palette entry `i`.
  std::uint32_t entry(std::size_t i) const { return to_[i]; }

 private:
  static constexpr unsigned shift(std::size_t k) { return static_cast<unsigned>(16 - 8 * k); }

  HdColors from_{};
  HdColors to_{};
  std::array<int, 3> gain_{256, 256, 256};
};

// The race's part of pixel `i` of a frame with a matte, over `c`.
std::uint32_t with_race(const HdFrame& f, std::size_t i, std::uint32_t c, const Recolour& table) {
  const std::uint32_t m = f.matte[i];
  if (m == 0) {
    return c;
  }
  const std::uint32_t at = f.shade[i] * 3U;
  const std::uint32_t k = std::min(at / 255U, 2U);
  const std::uint32_t race = mix(table.entry(0x10 + k), table.entry(0x11 + k), (at - k * 255U) * 256U / 255U);
  return mix(c, race, m + (m >> 7));
}

// The span of row `y` inside the ellipse of half axes (a, b) about (cx, cy).
float half_width(float y, float cy, float a, float b) {
  const float v = (y - cy) / b;
  const float q = 1.0F - v * v;
  return q <= 0.0F ? -1.0F : a * std::sqrt(q);
}

}  // namespace

void hd_wipe(HdCanvas& hd, const HdClip& clip, std::uint8_t color) {
  const Box b = twin_box(clip);
  const std::uint32_t c = hd.colors()[color];
  for_rows(b, [&](int y) { std::fill(hd.row(y) + b.x0, hd.row(y) + b.x1, c); });
  touch(hd, b);
}

void hd_translate(HdCanvas& hd, const HdClip& clip, const HazeTable& table) {
  const Box b = twin_box(clip);
  const Recolour recolour(hd.colors(), table);
  for_rows(b, [&](int y) {
    std::uint32_t* d = hd.row(y);
    for (int x = b.x0; x < b.x1; ++x) {
      d[x] = recolour(d[x]);
    }
  });
  touch(hd, b);
}

void hd_line(HdCanvas& hd, const HdClip& clip, int x0, int y0, int x1, int y1, std::uint8_t color) {
  const Box c = twin_box(clip);
  if (c.empty()) {
    return;
  }
  const std::uint32_t ink = hd.colors()[color];
  if (x0 == x1 || y0 == y1) {
    const Box b = Box{std::min(x0, x1) * K, std::min(y0, y1) * K, (std::max(x0, x1) + 1) * K,
                      (std::max(y0, y1) + 1) * K}
                      .cut(c);
    for (int y = b.y0; y < b.y1; ++y) {
      std::fill(hd.row(y) + b.x0, hd.row(y) + std::max(b.x0, b.x1), ink);
    }
    touch(hd, b);
    return;
  }
  // Along the longer axis, the pixels across around the line's middle.
  const bool steep = std::abs(y1 - y0) > std::abs(x1 - x0);
  float a0 = static_cast<float>((steep ? y0 : x0) * K) + kMiddle;
  float b0 = static_cast<float>((steep ? x0 : y0) * K) + kMiddle;
  float a1 = static_cast<float>((steep ? y1 : x1) * K) + kMiddle;
  float b1 = static_cast<float>((steep ? x1 : y1) * K) + kMiddle;
  if (a1 < a0) {
    std::swap(a0, a1);
    std::swap(b0, b1);
  }
  const float slope = (b1 - b0) / (a1 - a0);
  const float half = kLineHalf * std::sqrt(1.0F + slope * slope);
  const int from = std::max(static_cast<int>(std::ceil(a0 - 1.0F)), steep ? c.y0 : c.x0);
  const int to = std::min(static_cast<int>(std::floor(a1 + 1.0F)), (steep ? c.y1 : c.x1) - 1);
  const int low = steep ? c.x0 : c.y0;
  const int high = (steep ? c.x1 : c.y1) - 1;
  for (int a = from; a <= to; ++a) {
    const float m = b0 + (static_cast<float>(a) - a0) * slope;
    const int first = std::max(low, static_cast<int>(std::ceil(m - half - 0.5F)));
    const int last = std::min(high, static_cast<int>(std::floor(m + half + 0.5F)));
    for (int b = first; b <= last; ++b) {
      std::uint32_t& d = steep ? hd.row(a)[b] : hd.row(b)[a];
      blend(d, ink, half + 0.5F - std::abs(static_cast<float>(b) - m));
    }
  }
  touch(hd, Box{(std::min(x0, x1) - 1) * K, (std::min(y0, y1) - 1) * K, (std::max(x0, x1) + 2) * K,
                (std::max(y0, y1) + 2) * K}
                .cut(c));
}

void hd_far_line(HdCanvas& hd, const HdClip& clip, const HdFarLine& line, std::uint8_t color) {
  const Box c = twin_box(clip);
  const auto at = [](float v) { return v * K + kMiddle; };
  const bool steep = std::abs(line.b.y - line.a.y) > std::abs(line.b.x - line.a.x);
  const float a0 = at(steep ? line.a.y : line.a.x);
  const float a1 = at(steep ? line.b.y : line.b.x);
  const float b0 = at(steep ? line.a.x : line.a.y);
  const float b1 = at(steep ? line.b.x : line.b.y);
  constexpr float kFar = 1.0e6F;
  if (c.empty() || !(std::max({std::abs(a0), std::abs(a1), std::abs(b0), std::abs(b1)}) < kFar) || std::abs(a1 - a0) < 0.5F) {
    return;
  }
  const std::uint32_t index = static_cast<std::uint32_t>(color) << 24;
  const float slope = (b1 - b0) / (a1 - a0);
  const float half = line.half * std::sqrt(1.0F + slope * slope);
  const int from = std::max(static_cast<int>(std::ceil(std::min(a0, a1))), steep ? c.y0 : c.x0);
  const int to = std::min(static_cast<int>(std::floor(std::max(a0, a1))), (steep ? c.y1 : c.x1) - 1);
  const int low = steep ? c.x0 : c.y0;
  const int high = (steep ? c.x1 : c.y1) - 1;
  for (int a = from; a <= to; ++a) {
    const float t = std::clamp((static_cast<float>(a) - a0) / (a1 - a0), 0.0F, 1.0F) * static_cast<float>(HdFarLine::kLooks - 1);
    const auto i = std::min(static_cast<std::size_t>(t), HdFarLine::kLooks - 2);
    const float part = t - static_cast<float>(i);
    const HdFarLine::Look& p = line.looks[i];
    const HdFarLine::Look& q = line.looks[i + 1];
    const float cover = std::lerp(p.cover, q.cover, part);
    if (!(cover > 0.004F)) {
      continue;
    }
    std::uint32_t ink = index;
    for (std::size_t k = 0; k < 3; ++k) {
      const float v = std::clamp(std::lerp(p.colour[k], q.colour[k], part), 0.0F, 255.0F);
      ink |= static_cast<std::uint32_t>(v) << (16 - 8 * k);
    }
    const float m = b0 + (static_cast<float>(a) - a0) * slope;
    const int first = std::max(low, static_cast<int>(std::ceil(std::max(m - half - 0.5F, -1.0F))));
    const int last = std::min(high, static_cast<int>(std::floor(std::min(m + half + 0.5F, kFar))));
    for (int b = first; b <= last; ++b) {
      const float edge = std::min({half + 0.5F - std::abs(static_cast<float>(b) - m), 1.0F, 2 * half});
      blend(steep ? hd.row(a)[b] : hd.row(b)[a], ink, edge * std::min(cover, 1.0F));
    }
  }
  touch(hd, c);
}

void hd_dot(HdCanvas& hd, const HdClip& clip, int x, int y, std::uint8_t color) {
  const Box b = Box{x * K, y * K, (x + 1) * K, (y + 1) * K}.cut(twin_box(clip));
  const float cx = static_cast<float>(x * K) + kMiddle;
  const float cy = static_cast<float>(y * K) + kMiddle;
  for (int j = b.y0; j < b.y1; ++j) {
    for (int i = b.x0; i < b.x1; ++i) {
      blend(hd.row(j)[i], hd.colors()[color],
            K / 2.0F + 0.5F - std::hypot(static_cast<float>(i) - cx, static_cast<float>(j) - cy));
    }
  }
  touch(hd, b);
}

void hd_ellipse(HdCanvas& hd, const HdClip& clip, int x, int y, int rx, int ry, bool filled, std::uint8_t color) {
  const Box b =
      Box{(x - rx - 1) * K, (y - ry - 1) * K, (x + rx + 2) * K, (y + ry + 2) * K}.cut(twin_box(clip));
  if (b.empty() || rx <= 0 || ry <= 0) {
    return;
  }
  const std::uint32_t ink = hd.colors()[color];
  const float cx = static_cast<float>(x * K) + kMiddle;
  const float cy = static_cast<float>(y * K) + kMiddle;
  const float grow = filled ? K / 2.0F : 0.0F;
  const float a = static_cast<float>(rx * K) + grow;
  const float e = static_cast<float>(ry * K) + grow;
  const float half = filled ? 0.0F : kLineHalf;
  // The signed distance to the outline, to the first order.
  const auto distance = [&](float px, float py) {
    const float u = (px - cx) / a;
    const float v = (py - cy) / e;
    const float q = std::sqrt(u * u + v * v);
    const float g = std::hypot(u / a, v / e);
    return g == 0.0F ? -std::min(a, e) : (q - 1.0F) * q / g;
  };
  for_rows(b, [&](int j) {
    const float py = static_cast<float>(j);
    std::uint32_t* d = hd.row(j);
    const float outer = half_width(py, cy, a + half + 1.5F, e + half + 1.5F);
    if (outer < 0.0F) {
      return;
    }
    const float inner = half_width(py, cy, a - half - 1.5F, e - half - 1.5F);
    const int l0 = std::max(b.x0, static_cast<int>(std::floor(cx - outer)));
    const int r1 = std::min(b.x1 - 1, static_cast<int>(std::ceil(cx + outer)));
    const int l1 = inner < 0.0F ? r1 : static_cast<int>(std::ceil(cx - inner));
    const int r0 = inner < 0.0F ? r1 + 1 : static_cast<int>(std::floor(cx + inner));
    const auto edge = [&](int i) {
      const float s = distance(static_cast<float>(i), py);
      blend(d[i], ink, filled ? 0.5F - s : half + 0.5F - std::abs(s));
    };
    for (int i = l0; i <= std::min(l1, r1); ++i) {
      edge(i);
    }
    if (filled && l1 + 1 < r0) {
      const int f0 = std::max(l1 + 1, b.x0);
      const int f1 = std::min(r0, b.x1);
      if (f0 < f1) {
        std::fill(d + f0, d + f1, ink);
      }
    }
    for (int i = std::max({r0, l1 + 1, b.x0}); i <= r1; ++i) {
      edge(i);
    }
  });
  touch(hd, b);
}

void hd_shape(HdCanvas& hd, const HdClip& clip, const Shape& shape, int x, int y, const HazeTable* table) {
  if (!shape.hd || shape.empty()) {
    return;
  }
  if (hd.light() != nullptr && table == nullptr) {
    hd_shape_scaled(hd, clip, shape, static_cast<float>(x), static_cast<float>(y), 1, 1, nullptr);
    return;
  }
  const std::shared_ptr<HdFrame> f = shape.hd->frame(shape, hd.colors(), hd.moment());
  const int ox = (x + shape.x0) * K - f->margin_x;
  const int oy = (y + shape.y0) * K - f->margin_y;
  const Box b = Box{ox, oy, ox + f->width, oy + f->height}.cut(twin_box(clip));
  if (b.empty()) {
    return;
  }
  const auto start = [&](int j) {
    return static_cast<std::size_t>(j - oy) * static_cast<std::size_t>(f->width) + static_cast<std::size_t>(b.x0 - ox);
  };
  const auto put = [&](std::uint32_t& d, std::uint32_t c, std::size_t i) {
    const std::uint32_t t = f->alpha.empty() ? 255U : f->alpha[i];
    if (t == 255U) {
      d = c;
    } else if (t != 0) {
      d = mix(d, c, t + (t >> 7));
    }
  };
  if (table == nullptr) {
    for_rows(b, [&](int j) {
      std::size_t i = start(j);
      std::uint32_t* d = hd.row(j) + b.x0;
      if (f->alpha.empty()) {
        std::copy_n(f->pixels.begin() + static_cast<std::ptrdiff_t>(i), b.x1 - b.x0, d);
        return;
      }
      for (std::uint32_t* const end = d + (b.x1 - b.x0); d != end; ++d, ++i) {
        put(*d, f->pixels[i], i);
      }
    });
  } else {
    f->refine(hd.colors());
    const Recolour recolour(hd.colors(), *table);
    const bool matte = !f->matte.empty();
    for_rows(b, [&](int j) {
      std::size_t i = start(j);
      std::uint32_t* d = hd.row(j) + b.x0;
      for (std::uint32_t* const end = d + (b.x1 - b.x0); d != end; ++d, ++i) {
        if (!f->alpha.empty() && f->alpha[i] == 0) {
          continue;
        }
        put(*d, matte ? with_race(*f, i, recolour(f->base[i]), recolour) : recolour(f->pixels[i]), i);
      }
    });
  }
  touch(hd, b);
}

void hd_shape_scaled(HdCanvas& hd, const HdClip& clip, const Shape& shape, float x, float y, float scale_x,
                     float scale_y, const HazeTable* table) {
  if (!shape.hd || shape.empty() || scale_x <= 0.0F || scale_y <= 0.0F) {
    return;
  }
  const std::shared_ptr<HdFrame> f = shape.hd->frame(shape, hd.colors(), hd.moment());
  // Pixels fully or partly covered count from their edges here. The middle
  // of the hotspot's pixel stays where it is.
  const float hx = (x + 0.5F) * K;
  const float hy = (y + 0.5F) * K;
  const float left = hx + ((static_cast<float>(shape.x0) - 0.5F) * K - static_cast<float>(f->margin_x)) * scale_x;
  const float top = hy + ((static_cast<float>(shape.y0) - 0.5F) * K - static_cast<float>(f->margin_y)) * scale_y;
  const float right = left + static_cast<float>(f->width) * scale_x;
  const float bottom = top + static_cast<float>(f->height) * scale_y;
  constexpr float kFar = 1.0e6F;
  if (!(left > -kFar && right < kFar && top > -kFar && bottom < kFar)) {
    return;
  }
  const Box b = Box{static_cast<int>(std::floor(left)), static_cast<int>(std::floor(top)),
                    static_cast<int>(std::ceil(right)), static_cast<int>(std::ceil(bottom))}
                    .cut(twin_box(clip));
  if (b.empty()) {
    return;
  }
  if (table != nullptr) {
    f->refine(hd.colors());
  } else if (hd.light() != nullptr && hd.light()->spin != nullptr) {
    hd_globe_draw(hd, b.x0, b.y0, b.x1, b.y1, *f, *hd.light());
    return;
  }
  int level = 0;
  for (float s = std::max(scale_x, scale_y); s <= 0.5F && level < 6; s *= 2.0F) {
    ++level;
  }
  const HdFrame& m = f->mip(level);
  const std::optional<Recolour> recolour = table != nullptr ? std::optional<Recolour>(std::in_place, hd.colors(), *table) : std::nullopt;
  // Fixed point 16.16 steps in the source, from the middle of its pixels.
  const double du = m.width / static_cast<double>(right - left);
  const double dv = m.height / static_cast<double>(bottom - top);
  const auto step = static_cast<std::int64_t>(du * 65536.0);
  const int w = m.width;
  const int h = m.height;
  const bool solid = m.alpha.empty();
  const HdLight* const light = hd.light();
  for_rows(b, [&](int j) {
    const double v = (j + 0.5 - static_cast<double>(top)) * dv - 0.5;
    const int v0 = static_cast<int>(std::floor(v));
    if (v < -0.5 - dv || v > h - 0.5 + dv) {
      return;
    }
    const auto fv = static_cast<std::uint32_t>((v - v0) * 256.0);
    const int row0 = std::clamp(v0, 0, h - 1);
    const int row1 = std::clamp(v0 + 1, 0, h - 1);
    // How much of this row the picture covers, at its edges.
    const double cover_y = std::min(1.0, std::min(j + 1.0, static_cast<double>(bottom)) - std::max(static_cast<double>(j), static_cast<double>(top)));
    const auto edge_y = static_cast<std::uint32_t>(std::clamp(cover_y, 0.0, 1.0) * 256.0);
    const std::uint32_t* p0 = m.pixels.data() + static_cast<std::size_t>(row0) * static_cast<std::size_t>(w);
    const std::uint32_t* p1 = m.pixels.data() + static_cast<std::size_t>(row1) * static_cast<std::size_t>(w);
    const std::uint8_t* a0 = solid ? nullptr : m.alpha.data() + static_cast<std::size_t>(row0) * static_cast<std::size_t>(w);
    const std::uint8_t* a1 = solid ? nullptr : m.alpha.data() + static_cast<std::size_t>(row1) * static_cast<std::size_t>(w);
    std::int64_t u = static_cast<std::int64_t>(((b.x0 + 0.5 - static_cast<double>(left)) * du - 0.5) * 65536.0);
    std::uint32_t* d = hd.row(j);
    for (int i = b.x0; i < b.x1; ++i, u += step) {
      const int u0 = static_cast<int>(u >> 16);
      const auto fu = static_cast<std::uint32_t>((u >> 8) & 255);
      const int c0 = std::clamp(u0, 0, w - 1);
      const int c1 = std::clamp(u0 + 1, 0, w - 1);
      std::uint32_t t = 256;
      if (!solid) {
        const std::uint32_t top_a = a0[c0] * (256 - fu) + a0[c1] * fu;
        const std::uint32_t low_a = a1[c0] * (256 - fu) + a1[c1] * fu;
        t = (top_a * (256 - fv) + low_a * fv) >> 16;
        if (t == 0) {
          continue;
        }
        t += t >> 7;
      }
      if (i == b.x0 || i == b.x1 - 1) {
        const double cover = std::min(i + 1.0, static_cast<double>(right)) - std::max(static_cast<double>(i), static_cast<double>(left));
        t = t * static_cast<std::uint32_t>(std::clamp(cover, 0.0, 1.0) * 256.0) >> 8;
      }
      t = t * edge_y >> 8;
      std::uint32_t c = mix(mix(p0[c0], p0[c1], fu), mix(p1[c0], p1[c1], fu), fv);
      if (light != nullptr) {
        c = (*light)(c, i, j);
      }
      if (recolour) {
        c = (*recolour)(c);
      }
      d[i] = t >= 256 ? c : mix(d[i], c, t);
    }
  });
  touch(hd, b);
}

void hd_character(HdCanvas& hd, const HdClip& clip, const HdFont& font, int width, int x, int y, std::uint8_t c,
                  std::uint8_t ink) {
  if (ink == 0xff || c >= font.glyphs.size()) {
    return;
  }
  const std::vector<std::uint8_t>& g = font.glyphs[c];
  const int w = width * K;
  const int ox = x * K;
  const int oy = y * K - font.top;
  const Box b = Box{ox, oy, ox + w, oy + font.rows}.cut(twin_box(clip));
  const std::uint32_t color = hd.colors()[ink];
  for (int j = b.y0; j < b.y1; ++j) {
    std::uint32_t* d = hd.row(j);
    const std::uint8_t* s = g.data() + static_cast<std::size_t>(j - oy) * static_cast<std::size_t>(w);
    for (int i = b.x0; i < b.x1; ++i) {
      if (const std::uint32_t a = s[i - ox]; a != 0) {
        d[i] = mix(d[i], color, a + (a >> 7));
      }
    }
  }
  touch(hd, b);
}

void hd_polygon(HdCanvas& hd, const HdClip& clip, std::span<const HdPoint> v, std::uint8_t color,
                const HazeTable* table) {
  if (v.size() < 3) {
    return;
  }
  // Through the middles of the corners' pixels.
  std::vector<HdPoint> p(v.begin(), v.end());
  float y0 = std::numeric_limits<float>::max();
  float y1 = std::numeric_limits<float>::lowest();
  float x0 = y0;
  float x1 = y1;
  for (HdPoint& q : p) {
    q.x = q.x * K + kMiddle;
    q.y = q.y * K + kMiddle;
    x0 = std::min(x0, q.x);
    x1 = std::max(x1, q.x);
    y0 = std::min(y0, q.y);
    y1 = std::max(y1, q.y);
  }
  const Box c = twin_box(clip);
  const auto within = [](float a, int low, int high) {
    return static_cast<int>(std::clamp(a, static_cast<float>(low), static_cast<float>(high)));
  };
  const Box b = Box{within(std::floor(x0), c.x0, c.x1), within(std::ceil(y0), c.y0, c.y1),
                    within(std::ceil(x1) + 1.0F, c.x0, c.x1), within(std::ceil(y1) + 1.0F, c.y0, c.y1)}
                    .cut(c);
  const std::uint32_t ink = hd.colors()[color];
  const std::optional<Recolour> recolour = table != nullptr ? std::optional<Recolour>(std::in_place, hd.colors(), *table) : std::nullopt;
  for_rows(b, [&](int j) {
    const float y = static_cast<float>(j);
    float l = std::numeric_limits<float>::max();
    float r = std::numeric_limits<float>::lowest();
    for (std::size_t i = 0; i < p.size(); ++i) {
      const HdPoint& a = p[i];
      const HdPoint& e = p[(i + 1) % p.size()];
      if (a.y == e.y || y < std::min(a.y, e.y) || y > std::max(a.y, e.y)) {
        continue;
      }
      const float x = a.x + (e.x - a.x) * (y - a.y) / (e.y - a.y);
      l = std::min(l, x);
      r = std::max(r, x);
    }
    if (l > r) {
      return;
    }
    const int i0 = within(std::ceil(l), b.x0, b.x1);
    const int i1 = within(std::floor(r) + 1.0F, b.x0, b.x1);
    std::uint32_t* d = hd.row(j);
    if (!recolour) {
      std::fill(d + i0, d + std::max(i0, i1), ink);
      return;
    }
    for (int i = i0; i < i1; ++i) {
      d[i] = (*recolour)(d[i]);
    }
  });
  touch(hd, b);
}

void hd_picture(Image8& image, std::string_view file, const VgaPalette& palette) {
  HdStore* store = hd_store();
  if (store == nullptr) {
    return;
  }
  image.enable_hd();
  HdCanvas& hd = *image.hd_canvas();
  hd.set_palette(palette);
  const auto px = image.pixels();
  const std::shared_ptr<HdFrame> f = store->load(HdStore::key(file), 0, image.width(), image.height(),
                                                 std::vector<std::int16_t>(px.begin(), px.end()), hd.colors());
  for (int y = 0; y < hd.height(); ++y) {
    std::copy_n(f->pixels.begin() + static_cast<std::ptrdiff_t>(y) * hd.width(), hd.width(), hd.row(y));
  }
}

}  // namespace oa
