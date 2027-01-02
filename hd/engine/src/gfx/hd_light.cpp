#include "gfx/hd_light.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <numbers>
#include <random>
#include <vector>

#include "assets/hd_store.h"
#include "core/hd_canvas.h"
#include "core/parallel.h"
#include "gfx/hd_globe.h"

namespace oa {

namespace {

constexpr int K = kHdScale;
constexpr int kRows = 16;

struct Box {
  int x0;
  int y0;
  int x1;
  int y1;
  bool empty() const { return x1 <= x0 || y1 <= y0; }
};

// The twin pixels of `pane` within `reach` of the light's middle.
Box box_around(const Image8& window, const Pane& pane, const HdLight& light, float reach) {
  const auto edge = [](float v, int low, int high) {
    return static_cast<int>(std::clamp(v, static_cast<float>(low), static_cast<float>(high)));
  };
  const int left = std::max(pane.x0, 0) * K;
  const int top = std::max(pane.y0, 0) * K;
  const int right = (std::min(pane.x1, window.width() - 1) + 1) * K;
  const int bottom = (std::min(pane.y1, window.height() - 1) + 1) * K;
  if (right <= left || bottom <= top) {
    return {0, 0, 0, 0};
  }
  return {edge(light.cx - reach, left, right), edge(light.cy - reach, top, bottom), edge(light.cx + reach + 1, left, right),
          edge(light.cy + reach + 1, top, bottom)};
}

constexpr float kSoft = 170;

std::uint32_t scaled(std::uint32_t c, const HdColour& by) {
  const auto part = [&](unsigned shift, std::size_t k) {
    float v = static_cast<float>((c >> shift) & 255U) * by[k];
    if (v > kSoft) {  // no flat white patches
      v = kSoft + (v - kSoft) * (255 - kSoft) / (v - kSoft + 255 - kSoft);
    }
    return static_cast<std::uint32_t>(v) << shift;
  };
  return (c & 0xff000000U) | part(16, 0) | part(8, 1) | part(0, 2);
}

void add(std::uint32_t& d, const HdColour& light, float t) {
  const auto part = [&](unsigned shift, std::size_t k) {
    const float v = static_cast<float>((d >> shift) & 255U) + light[k] * t;
    return static_cast<std::uint32_t>(std::min(255.0F, v)) << shift;
  };
  d = (d & 0xff000000U) | part(16, 0) | part(8, 1) | part(0, 2);
}

// The night is not black: a planet's kind has to be seen.
constexpr HdColour kNight = {0.34F, 0.37F, 0.46F};

// The ball's own pixels of brightness `out`, lit.
std::uint32_t on_ball(const HdLight& light, std::uint32_t c, float dx, float dy, float dz, float out) {
  const float facing = dx * light.to_sun[0] + dy * light.to_sun[1] - dz * light.to_sun[2];
  const float t = HdLight::day(facing);
  const float bright = t * (0.75F + 1.60F * std::max(0.0F, facing));
  // Low sun is redder.
  const float low = 4 * t * (1 - t);
  return scaled(c, {((1 - t) * kNight[0] + bright * light.sun[0] * (1 + 0.08F * low)) * out,
                    ((1 - t) * kNight[1] + bright * light.sun[1]) * out,
                    ((1 - t) * kNight[2] + bright * light.sun[2] * (1 - 0.10F * low)) * out});
}

}  // namespace

float HdLight::day(float facing) {
  const float t = std::clamp((facing + 0.12F) / 0.50F, 0.0F, 1.0F);
  return t * t * (3 - 2 * t);
}

std::uint32_t HdLight::operator()(std::uint32_t c, int x, int y) const {
  float dx = (static_cast<float>(x) + 0.5F - cx) / radius;
  float dy = (static_cast<float>(y) + 0.5F - cy) / radius;
  if (!ball) {
    const float side = std::clamp(dx * to_sun[0] + dy * to_sun[1], -1.0F, 1.0F);
    const float t = std::clamp(1.0F - 0.22F * to_sun[2] + 0.38F * side, 0.55F, 1.45F);
    return scaled(c, {t * (0.6F + 0.4F * sun[0]), t * (0.6F + 0.4F * sun[1]), t * (0.6F + 0.4F * sun[2])});
  }
  const float q = dx * dx + dy * dy;
  float dz = 0;
  if (q < 1) {
    dz = std::sqrt(1 - q);
  } else {
    const float n = 1 / std::sqrt(q);
    dx *= n;
    dy *= n;
  }
  // The light painted into the pictures, as measured over all of them, is
  // taken out first.
  const float painted = std::clamp(0.525F + 0.453F * dx - 0.372F * dy + 0.680F * dz, 0.50F, 1.45F);
  return on_ball(*this, c, dx, dy, dz, 1 / (0.25F + 0.75F * painted));
}

std::uint32_t HdLight::lit(std::uint32_t c, float dx, float dy, float dz) const { return on_ball(*this, c, dx, dy, dz, 1); }

HdLit::HdLit(Image8& window, const HdLight* light) : hd_(light != nullptr ? window.hd() : nullptr) {
  if (hd_ != nullptr) {
    hd_->set_light(light);
  }
}

HdLit::~HdLit() {
  if (hd_ != nullptr) {
    hd_->set_light(nullptr);
  }
}

HdColour vfx_colour_of(const Image8& window, const Shape& shape) {
  const HdCanvas* hd = window.hd_canvas();
  if (hd == nullptr || !shape.hd || shape.empty()) {
    return {1, 1, 1};
  }
  const std::shared_ptr<HdFrame> f = shape.hd->frame(shape, hd->colors());
  const HdFrame& small = f->mip(5);
  HdColour c{};
  for (std::size_t i = 0; i < small.pixels.size(); ++i) {
    const float a = small.alpha.empty() ? 1.0F : static_cast<float>(small.alpha[i]) / 255.0F;
    for (std::size_t k = 0; k < 3; ++k) {
      c[k] += a * static_cast<float>((small.pixels[i] >> (16 - 8 * k)) & 255U);
    }
  }
  const float most = std::max({c[0], c[1], c[2], 1.0F});
  return {c[0] / most, c[1] / most, c[2] / most};
}

HdDisc vfx_disc_of(const Image8& window, const Shape& shape) {
  const float w = static_cast<float>(shape.x1 - shape.x0 + 1);
  const float h = static_cast<float>(shape.y1 - shape.y0 + 1);
  HdDisc disc{static_cast<float>(shape.x0 + shape.x1) / 2, static_cast<float>(shape.y0 + shape.y1) / 2, std::max(w, h) / 2};
  const HdCanvas* hd = window.hd_canvas();
  if (hd == nullptr || !shape.hd || shape.empty()) {
    return disc;
  }
  const std::shared_ptr<HdFrame> f = shape.hd->frame(shape, hd->colors());
  const HdDisc own = hd_disc_of(*f);
  if (own.radius > 0) {
    disc.x = (own.x - static_cast<float>(f->margin_x)) / K + static_cast<float>(shape.x0) - 0.5F;
    disc.y = (own.y - static_cast<float>(f->margin_y)) / K + static_cast<float>(shape.y0) - 0.5F;
    disc.radius = own.radius / K;
  }
  return disc;
}

HdDisc hd_disc_of(const HdFrame& f) {
  // Every other pixel is enough. Not a smaller copy: those round their sizes.
  double area = 0;
  double sx = 0;
  double sy = 0;
  const auto w2 = static_cast<std::size_t>(f.width);
  for (std::size_t y = 0; y < f.alpha.size() / w2; y += 2) {
    const std::uint8_t* a = f.alpha.data() + y * w2;
    for (std::size_t x = 0; x < w2; x += 2) {
      const double v = a[x] / 255.0;
      area += v;
      sx += v * static_cast<double>(x);
      sy += v * static_cast<double>(y);
    }
  }
  if (area < 1) {
    return {};
  }
  return {static_cast<float>(sx / area + 0.5), static_cast<float>(sy / area + 0.5),
          static_cast<float>(std::sqrt(4 * area / std::numbers::pi))};
}

void vfx_air(Image8& window, const Pane& pane, const HdLight& light, const HdColour& colour, float strength) {
  HdCanvas* hd = window.hd();
  if (hd == nullptr || !(light.radius > 2) || !(strength > 0)) {
    return;
  }
  const float r = light.radius;
  const float high = std::max(3.0F, r * 0.13F);  // how far the glow reaches outside
  const Box b = box_around(window, pane, light, r + high);
  if (b.empty()) {
    return;
  }
  const HdColour c = {255 * colour[0] * strength, 255 * colour[1] * strength, 255 * colour[2] * strength};
  parallel_for((b.y1 - b.y0 + kRows - 1) / kRows, [&](int part) {
    for (int y = b.y0 + part * kRows; y < std::min(b.y1, b.y0 + (part + 1) * kRows); ++y) {
      std::uint32_t* d = hd->row(y);
      const float dy = static_cast<float>(y) + 0.5F - light.cy;
      for (int x = b.x0; x < b.x1; ++x) {
        const float dx = static_cast<float>(x) + 0.5F - light.cx;
        const float q = dx * dx + dy * dy;
        if (q >= (r + high) * (r + high) || q < r * r * 0.36F) {
          continue;
        }
        const float far = std::sqrt(q);
        const float in = std::min(far / r, 1.0F);
        const float dz = std::sqrt(1 - in * in);
        const float facing = (dx * light.to_sun[0] + dy * light.to_sun[1]) / far * in - dz * light.to_sun[2];
        // The air goes on a little into the night.
        const float lit = std::clamp((facing + 0.25F) / 0.9F, 0.0F, 1.0F);
        float t = 0;
        if (far <= r) {
          const float edge = 1 - dz;
          t = 0.80F * edge * edge * edge;
        } else {
          const float up = 1 - (far - r) / high;
          t = 0.80F * up * up * up;
        }
        if (t *= lit; t > 0.004F) {
          add(d[x], c, t);
        }
      }
    }
  });
  hd->touch(b.x0 / K, b.y0 / K, (b.x1 - 1) / K, (b.y1 - 1) / K);
}

void vfx_air_of(Image8& window, const Pane& pane, const HdLight& light, const Shape& shape) {
  const HdColour c = vfx_colour_of(window, shape);
  const float colourful = 1 - std::min({c[0], c[1], c[2]});
  vfx_air(window, pane, light, {0.5F * c[0] + 0.20F, 0.5F * c[1] + 0.31F, 0.5F * c[2] + 0.50F},
          std::clamp(colourful * 2.2F, 0.0F, 1.0F));
}

void vfx_glow_line(Image8& window, const Pane& pane, int x0, int y0, int x1, int y1, std::uint8_t color, float reach,
                   float power) {
  HdCanvas* hd = window.hd();
  if (hd == nullptr || !(reach > 0) || !(power > 0)) {
    return;
  }
  const auto at = [](int origin, int v) { return (static_cast<float>(origin + v) + 0.5F) * K; };
  const float ax = at(pane.x0, x0);
  const float ay = at(pane.y0, y0);
  const float lx = at(pane.x0, x1) - ax;
  const float ly = at(pane.y0, y1) - ay;
  const float r = reach * K;
  const float length2 = lx * lx + ly * ly;
  // The box is that of a ball around the line.
  HdLight round;
  round.cx = ax + lx / 2;
  round.cy = ay + ly / 2;
  Box b = box_around(window, pane, round, std::max(std::abs(lx), std::abs(ly)) / 2 + r);
  b.x0 = std::max(b.x0, static_cast<int>(std::min(ax, ax + lx) - r));
  b.x1 = std::min(b.x1, static_cast<int>(std::max(ax, ax + lx) + r) + 1);
  b.y0 = std::max(b.y0, static_cast<int>(std::min(ay, ay + ly) - r));
  b.y1 = std::min(b.y1, static_cast<int>(std::max(ay, ay + ly) + r) + 1);
  if (b.empty()) {
    return;
  }
  const std::uint32_t ink = hd->colors()[color];
  const HdColour c = {static_cast<float>((ink >> 16) & 255U), static_cast<float>((ink >> 8) & 255U),
                      static_cast<float>(ink & 255U)};
  parallel_for((b.y1 - b.y0 + kRows - 1) / kRows, [&](int part) {
    for (int y = b.y0 + part * kRows; y < std::min(b.y1, b.y0 + (part + 1) * kRows); ++y) {
      std::uint32_t* d = hd->row(y);
      const float py = static_cast<float>(y) + 0.5F - ay;
      // Only the part of the row near the line.
      int from = b.x0;
      int to = b.x1;
      if (std::abs(ly) > 1) {
        const float wide = r * std::sqrt(length2) / std::abs(ly) + 1;
        const float middle = ax + lx * std::clamp(py / ly, 0.0F, 1.0F);
        const float spare = std::abs(lx / ly) * r;
        from = std::max(from, static_cast<int>(middle - wide - spare));
        to = std::min(to, static_cast<int>(middle + wide + spare) + 1);
      }
      for (int x = from; x < to; ++x) {
        const float px = static_cast<float>(x) + 0.5F - ax;
        const float t = length2 > 0 ? std::clamp((px * lx + py * ly) / length2, 0.0F, 1.0F) : 0.0F;
        const float dx = px - t * lx;
        const float dy = py - t * ly;
        const float q = (dx * dx + dy * dy) / (r * r);
        if (q < 1) {
          const float near = 1 - q;
          add(d[x], c, power * near * near * near);
        }
      }
    }
  });
  hd->touch(b.x0 / K, b.y0 / K, (b.x1 - 1) / K, (b.y1 - 1) / K);
}

void vfx_dim(Image8& window, const Pane& pane, int x0, int y0, int x1, int y1, float soft, float amount) {
  HdCanvas* hd = window.hd();
  if (hd == nullptr || x1 < x0 || y1 < y0 || !(soft > 0)) {
    return;
  }
  const auto left = static_cast<float>((pane.x0 + x0) * K);
  const auto top = static_cast<float>((pane.y0 + y0) * K);
  const auto right = static_cast<float>((pane.x0 + x1 + 1) * K);
  const auto bottom = static_cast<float>((pane.y0 + y1 + 1) * K);
  const float reach = soft * K;
  HdLight round;
  round.cx = (left + right) / 2;
  round.cy = (top + bottom) / 2;
  Box b = box_around(window, pane, round, std::max(right - left, bottom - top) / 2 + reach);
  b.y0 = std::max(b.y0, static_cast<int>(top - reach));
  b.y1 = std::min(b.y1, static_cast<int>(bottom + reach) + 1);
  if (b.empty()) {
    return;
  }
  for (int y = b.y0; y < b.y1; ++y) {
    std::uint32_t* d = hd->row(y);
    const float v = static_cast<float>(y) + 0.5F;
    const float dy = std::max({top - v, v - bottom, 0.0F}) / reach;
    for (int x = b.x0; x < b.x1; ++x) {
      const float u = static_cast<float>(x) + 0.5F;
      const float dx = std::max({left - u, u - right, 0.0F}) / reach;
      const float in = 1 - std::min(1.0F, dx * dx + dy * dy);
      const float by = 1 - amount * in * in;
      d[x] = scaled(d[x], {by, by, by});
    }
  }
  hd->touch(b.x0 / K, b.y0 / K, (b.x1 - 1) / K, (b.y1 - 1) / K);
}

void vfx_trail(Image8& window, const Pane& pane, const HdTrailEnd& from, const HdTrailEnd& to, std::uint8_t color) {
  HdCanvas* hd = window.hd();
  const float most = std::max(from.half, to.half) * K;
  if (hd == nullptr || !(most > 0) || !(std::max(from.power, to.power) > 0)) {
    return;
  }
  const auto at = [](int origin, float v) { return (static_cast<float>(origin) + v + 0.5F) * K; };
  const float ax = at(pane.x0, from.x);
  const float ay = at(pane.y0, from.y);
  const float lx = at(pane.x0, to.x) - ax;
  const float ly = at(pane.y0, to.y) - ay;
  const float length2 = lx * lx + ly * ly;
  constexpr float kFar = 1.0e5F;
  if (!(std::abs(ax) < kFar && std::abs(ay) < kFar && std::abs(lx) < kFar && std::abs(ly) < kFar)) {
    return;
  }
  HdLight round;
  round.cx = ax + lx / 2;
  round.cy = ay + ly / 2;
  Box b = box_around(window, pane, round, std::max(std::abs(lx), std::abs(ly)) / 2 + most);
  b.x0 = std::max(b.x0, static_cast<int>(std::min(ax, ax + lx) - most));
  b.x1 = std::min(b.x1, static_cast<int>(std::max(ax, ax + lx) + most) + 1);
  b.y0 = std::max(b.y0, static_cast<int>(std::min(ay, ay + ly) - most));
  b.y1 = std::min(b.y1, static_cast<int>(std::max(ay, ay + ly) + most) + 1);
  if (b.empty()) {
    return;
  }
  const std::uint32_t ink = hd->colors()[color];
  // The owner's colour, lightened: a glow, not paint.
  const auto part = [&](unsigned shift, float with) { return 0.62F * static_cast<float>((ink >> shift) & 255U) + 0.38F * with; };
  const HdColour halo = {part(16, 120), part(8, 180), part(0, 255)};
  parallel_for((b.y1 - b.y0 + kRows - 1) / kRows, [&](int rows) {
    for (int y = b.y0 + rows * kRows; y < std::min(b.y1, b.y0 + (rows + 1) * kRows); ++y) {
      std::uint32_t* d = hd->row(y);
      const float py = static_cast<float>(y) + 0.5F - ay;
      for (int x = b.x0; x < b.x1; ++x) {
        const float px = static_cast<float>(x) + 0.5F - ax;
        const float t = length2 > 0 ? std::clamp((px * lx + py * ly) / length2, 0.0F, 1.0F) : 1.0F;
        const float half = std::lerp(from.half, to.half, t) * K;
        const float dx = px - t * lx;
        const float dy = py - t * ly;
        const float q = (dx * dx + dy * dy) / (half * half);
        if (!(q < 1)) {
          continue;
        }
        const float power = std::lerp(from.power, to.power, t);
        const float near = 1 - q;
        const float glow = 0.80F * power * near * near * near;
        add(d[x], halo, glow);
        if (const float hot = 1 - q * 14; hot > 0) {
          add(d[x], {255, 250, 240}, 0.85F * power * power * hot * hot);
        }
      }
    }
  });
  hd->touch(b.x0 / K, b.y0 / K, (b.x1 - 1) / K, (b.y1 - 1) / K);
}

void vfx_towns(Image8& window, const Pane& pane, const HdLight& light, std::uint32_t seed, int count) {
  HdCanvas* hd = window.hd();
  if (hd == nullptr || !(light.radius > 6) || count <= 0) {
    return;
  }
  const Box b = box_around(window, pane, light, light.radius);
  if (b.empty()) {
    return;
  }
  std::mt19937 rng(seed * 2654435761U + 5U);
  const auto pick = [&](float a, float z) {
    return a + (z - a) * static_cast<float>(rng() >> 8) / static_cast<float>(1U << 24);
  };
  // Towns keep together, around a few places: how far round the ball (1: all
  // the way) and how high.
  struct Place {
    float turn;
    float height;
  };
  std::vector<Place> places;
  for (int i = 0; i < 28; ++i) {
    places.push_back({pick(0, 1), pick(-0.75F, 0.75F)});
  }
  const HdSpin still;
  const HdSpin& spin = light.spin != nullptr ? *light.spin : still;
  const float size = std::clamp(light.radius * 0.0075F, 0.62F, 1.9F);
  const int reach = static_cast<int>(size * 3) + 1;
  for (int i = 0; i < 2 * count; ++i) {  // half of them are behind
    const Place& p = places[static_cast<std::size_t>(rng() % places.size())];
    const float wide = 0.34F * pick(0, 1) * pick(0, 1);
    const float turn = pick(0, 6.2832F);
    const float power = 0.18F + 0.72F * std::pow(pick(0, 1), 3.0F);
    const float round = p.turn + wide * std::cos(turn) * 0.16F;
    const float height = std::clamp(p.height + wide * std::sin(turn), -0.95F, 0.95F);
    const auto [u, v, dz] = hd_spot(spin, round, height);
    if (dz < 0.20F) {
      continue;
    }
    const float clear = std::min(1.0F, (dz - 0.20F) * 5) * (1 - hd_clouds_at(spin, round, height));
    const float night = clear * (1 - HdLight::day(u * light.to_sun[0] + v * light.to_sun[1] - dz * light.to_sun[2] + 0.10F));
    if (night < 0.05F) {
      continue;
    }
    const float mx = light.cx + u * light.radius;
    const float my = light.cy + v * light.radius;
    for (int y = std::max(b.y0, static_cast<int>(my) - reach); y < std::min(b.y1, static_cast<int>(my) + reach + 1); ++y) {
      for (int x = std::max(b.x0, static_cast<int>(mx) - reach); x < std::min(b.x1, static_cast<int>(mx) + reach + 1); ++x) {
        const float dx = static_cast<float>(x) + 0.5F - mx;
        const float dy = static_cast<float>(y) + 0.5F - my;
        const float t = night * power * std::exp(-(dx * dx + dy * dy) / (2 * size * size));
        if (t > 0.01F) {
          add(hd->row(y)[x], {255, 186, 104}, t);
        }
      }
    }
  }
  hd->touch(b.x0 / K, b.y0 / K, (b.x1 - 1) / K, (b.y1 - 1) / K);
}

}  // namespace oa
