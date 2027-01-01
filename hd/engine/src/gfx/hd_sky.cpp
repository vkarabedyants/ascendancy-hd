#include "gfx/hd_sky.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <random>
#include <vector>

#include "assets/hd_store.h"
#include "core/hd_canvas.h"
#include "core/parallel.h"

namespace oa {

namespace {

constexpr int K = kHdScale;
constexpr int kStars = 9000;
// The band is worked out at every 16th twin pixel, and smooth between.
constexpr int kCell = 16;
constexpr int kRows = 16;

using Colour = std::array<float, 3>;

struct Vec {
  float x;
  float y;
  float z;
};

Vec unit(Vec v) {
  const float n = 1.0F / std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
  return {v.x * n, v.y * n, v.z * n};
}
float dot(const Vec& a, const Vec& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }

struct Box {
  int x0;
  int y0;
  int x1;
  int y1;
};

Box twin_box(const Image8& window, const Pane& pane) {
  return {std::max(pane.x0, 0) * K, std::max(pane.y0, 0) * K, (std::min(pane.x1, window.width() - 1) + 1) * K,
          (std::min(pane.y1, window.height() - 1) + 1) * K};
}

// The palette index the sky's pixels carry: that of the brightest entry,
// which the fades of the palette darken and lighten as a whole.
std::uint32_t bright_index(const HdColors& colors) {
  std::uint32_t best = 0;
  std::uint32_t most = 0;
  for (std::uint32_t i = 0; i < colors.size(); ++i) {
    const std::uint32_t c = colors[i];
    const std::uint32_t sum = ((c >> 16) & 255U) + ((c >> 8) & 255U) + (c & 255U);
    if (sum > most && !(i >= 0x10 && i < 0x30)) {
      most = sum;
      best = i;
    }
  }
  return best << 24;
}

// A number in 0..1 of a lattice point.
float lattice(int x, int y, int z, std::uint32_t seed) {
  std::uint32_t h = seed ^ (static_cast<std::uint32_t>(x) * 0x8da6b343U) ^ (static_cast<std::uint32_t>(y) * 0xd8163841U) ^
                    (static_cast<std::uint32_t>(z) * 0xcb1ab31fU);
  h = (h ^ (h >> 13)) * 0x5bd1e995U;
  return static_cast<float>((h ^ (h >> 15)) & 0xffffU) / 65535.0F;
}

float noise(Vec p, std::uint32_t seed) {
  const int x = static_cast<int>(std::floor(p.x));
  const int y = static_cast<int>(std::floor(p.y));
  const int z = static_cast<int>(std::floor(p.z));
  const auto ease = [](float t) { return t * t * (3.0F - 2.0F * t); };
  const float u = ease(p.x - static_cast<float>(x));
  const float v = ease(p.y - static_cast<float>(y));
  const float w = ease(p.z - static_cast<float>(z));
  const auto line = [&](int j, int k) {
    return std::lerp(lattice(x, y + j, z + k, seed), lattice(x + 1, y + j, z + k, seed), u);
  };
  return std::lerp(std::lerp(line(0, 0), line(1, 0), v), std::lerp(line(0, 1), line(1, 1), v), w);
}

// Noise of several sizes, about 0..1 with the middle at 0.5.
float clouds(Vec p, std::uint32_t seed, std::uint32_t sizes = 5) {
  float sum = 0;
  float part = 0.5F;
  for (std::uint32_t k = 0; k < sizes; ++k) {
    sum += part * noise(p, seed + k * 101U);
    part *= 0.55F;
    p = {p.x * 2.1F + 7.3F, p.y * 2.1F + 1.9F, p.z * 2.1F + 4.1F};
  }
  return sum;
}

// An even but irregular offset for the last bit, or the dim slopes show as
// steps.
constexpr int kDither = 64;
using DitherRow = std::array<float, kDither>;
const DitherRow& dither_row(int y) {
  static const std::array<DitherRow, kDither> rows = [] {
    std::array<DitherRow, kDither> out{};
    for (int j = 0; j < kDither; ++j) {
      for (int i = 0; i < kDither; ++i) {
        const float v = 0.06711056F * static_cast<float>(i) + 0.00583715F * static_cast<float>(j);
        const float w = 52.9829189F * (v - std::floor(v));
        out[static_cast<std::size_t>(j)][static_cast<std::size_t>(i)] = w - std::floor(w);
      }
    }
    return out;
  }();
  return rows[static_cast<std::size_t>(y % kDither)];
}

std::uint32_t add_light(std::uint32_t p, const Colour& c, float t) {
  const auto part = [&](unsigned shift, std::size_t k) {
    const float v = static_cast<float>((p >> shift) & 255U) + c[k] * t;
    return static_cast<std::uint32_t>(std::min(255.0F, v)) << shift;
  };
  return (p & 0xff000000U) | part(16, 0) | part(8, 1) | part(0, 2);
}

struct FarStar {
  Vec at;
  Colour colour;
  float power;
  float size;
};

// One sky: its stars, and which way its band lies.
struct Sky {
  std::uint32_t seed = 0;
  Vec pole{};
  Vec heart{};
  std::vector<FarStar> stars;
};

Sky make_sky(std::uint32_t seed) {
  Sky sky;
  sky.seed = seed;
  std::mt19937 rng(seed * 2654435761U + 17U);
  const auto pick = [&](float a, float b) {
    return a + (b - a) * static_cast<float>(rng() >> 8) / static_cast<float>(1U << 24);
  };
  const auto direction = [&] {
    const float z = pick(-1, 1);
    const float a = pick(0, 2 * std::numbers::pi_v<float>);
    const float r = std::sqrt(std::max(0.0F, 1 - z * z));
    return Vec{r * std::cos(a), z, r * std::sin(a)};
  };
  // The band crosses the view: its pole leans, but not to the horizon.
  const float lean = pick(0.25F, 0.75F);
  const float turn = pick(0, 2 * std::numbers::pi_v<float>);
  sky.pole = {std::sin(lean) * std::cos(turn), std::cos(lean), std::sin(lean) * std::sin(turn)};
  const Vec any = direction();
  const float off = dot(any, sky.pole);
  sky.heart = unit({any.x - off * sky.pole.x, any.y - off * sky.pole.y, any.z - off * sky.pole.z});
  sky.stars.reserve(kStars);
  while (sky.stars.size() < static_cast<std::size_t>(kStars)) {
    FarStar s{};
    s.at = direction();
    const float h = dot(s.at, sky.pole);
    if (pick(0, 1) > 0.45F + 0.55F * std::exp(-h * h / 0.05F)) {  // more of them in the band
      continue;
    }
    // Most are at the edge of what can be seen.
    s.power = 0.16F + 0.64F * std::pow(pick(0, 1), 6.0F);
    s.size = 1.1F + 0.6F * s.power;
    const float heat = pick(0, 1);
    s.colour = heat < 0.25F   ? Colour{255, 205, 160}
               : heat < 0.45F ? Colour{255, 235, 210}
               : heat < 0.75F ? Colour{235, 240, 255}
                              : Colour{170, 200, 255};
    sky.stars.push_back(s);
  }
  return sky;
}

// The pictures of the last views: most draws of a battle are of the same.
struct Picture {
  SkyView view;
  Box box{0, 0, 0, 0};
  std::uint32_t index = 0;
  std::vector<std::uint32_t> pixels;
};

void paint(Picture& out, const Sky& sky, int left, int top) {
  const SkyView& view = out.view;
  const int w = out.box.x1 - out.box.x0;
  const int h = out.box.y1 - out.box.y0;
  out.pixels.assign(static_cast<std::size_t>(w) * static_cast<std::size_t>(h), out.index);
  const auto& m = view.rotation;
  // The middle of the view, in this picture's pixels.
  const float mx = static_cast<float>((left + view.cx) * K - out.box.x0) + (K - 1) / 2.0F;
  const float my = static_cast<float>((top + view.cy) * K - out.box.y0) + (K - 1) / 2.0F;
  const float focal = view.focal * K;
  {
    const int nx = (w + kCell - 1) / kCell + 1;
    const int ny = (h + kCell - 1) / kCell + 1;
    std::vector<Colour> cells(static_cast<std::size_t>(nx) * static_cast<std::size_t>(ny));
    parallel_for(ny, [&](int j) {
      for (int i = 0; i < nx; ++i) {
        const Vec v = unit({(static_cast<float>(i * kCell) - mx) / focal, (static_cast<float>(j * kCell) - my) / focal, 1});
        // Back from the camera's axes to the galaxy's.
        const Vec d = {m[0] * v.x + m[3] * v.y + m[6] * v.z, m[1] * v.x + m[4] * v.y + m[7] * v.z,
                       m[2] * v.x + m[5] * v.y + m[8] * v.z};
        const Vec p = {d.x * 5.0F + 20, d.y * 5.0F + 20, d.z * 5.0F + 20};
        const float wave = clouds({p.x * 0.6F, p.y * 0.6F, p.z * 0.6F}, sky.seed + 7U, 3);
        const float high = dot(d, sky.pole) + (wave - 0.5F) * 0.22F;
        const float middle = 0.5F + 0.5F * dot(d, sky.heart);
        const float dust = clouds(p, sky.seed + 1U);
        const float lanes = clouds({p.x * 2.2F, p.y * 2.2F, p.z * 2.2F}, sky.seed + 3U);
        float band = std::exp(-high * high / 0.030F) * (0.35F + 0.65F * middle * middle);
        band *= std::clamp((dust - 0.22F) * 2.2F, 0.0F, 1.6F);
        // Dark lanes along its middle.
        band *= 1.0F - 0.75F * std::exp(-high * high / 0.004F) * std::clamp((lanes - 0.42F) * 5.0F, 0.0F, 1.0F);
        const float veil = std::clamp((wave - 0.50F) * 3.0F, 0.0F, 1.0F) * dust;  // gas far from the band
        const float warm = middle * middle;
        const float tint = std::clamp(lanes * 2.5F - 0.75F, 0.0F, 1.0F);  // from blue to purple
        cells[static_cast<std::size_t>(j * nx + i)] = {
            (band * std::lerp(20.0F, 54.0F, warm) + veil * std::lerp(4.0F, 16.0F, tint)),
            (band * std::lerp(29.0F, 35.0F, warm) + veil * std::lerp(9.0F, 4.0F, tint)),
            (band * std::lerp(60.0F, 38.0F, warm) + veil * std::lerp(24.0F, 19.0F, tint))};
      }
    });
    parallel_for((h + kRows - 1) / kRows, [&](int part) {
      for (int y = part * kRows; y < std::min(h, (part + 1) * kRows); ++y) {
        const float fy = static_cast<float>(y % kCell) / kCell;
        const Colour* a = cells.data() + static_cast<std::ptrdiff_t>(y / kCell) * nx;
        const Colour* b = a + nx;
        std::uint32_t* d = out.pixels.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(w);
        const DitherRow& grain = dither_row(y);
        for (int i = 0; i * kCell < w; ++i) {
          Colour now{};
          Colour step{};
          for (std::size_t k = 0; k < 3; ++k) {
            now[k] = std::lerp(a[i][k], b[i][k], fy);
            step[k] = (std::lerp(a[i + 1][k], b[i + 1][k], fy) - now[k]) / kCell;
          }
          const int from = i * kCell;
          const float* t = grain.data() + from % kDither;
          const int n = std::min(w - from, kCell);
          for (int x = 0; x < n; ++x) {
            const auto at = static_cast<float>(x);
            const auto red = static_cast<std::int32_t>(now[0] + at * step[0] + t[x]);
            const auto green = static_cast<std::int32_t>(now[1] + at * step[1] + t[x]);
            const auto blue = static_cast<std::int32_t>(now[2] + at * step[2] + t[x]);
            d[from + x] = out.index | static_cast<std::uint32_t>((red << 16) | (green << 8) | blue);
          }
        }
      }
    });
  }
  for (const FarStar& s : sky.stars) {
    const float z = m[6] * s.at.x + m[7] * s.at.y + m[8] * s.at.z;
    if (z < 0.2F) {
      continue;
    }
    const float x = mx + focal * (m[0] * s.at.x + m[1] * s.at.y + m[2] * s.at.z) / z;
    const float y = my + focal * (m[3] * s.at.x + m[4] * s.at.y + m[5] * s.at.z) / z;
    const int reach = s.power > 0.3F ? 4 : 3;
    if (x < 0 || y < 0 || x >= static_cast<float>(w) || y >= static_cast<float>(h)) {
      continue;
    }
    const int ix = static_cast<int>(x);
    const int iy = static_cast<int>(y);
    for (int j = std::max(0, iy - reach); j <= std::min(h - 1, iy + reach); ++j) {
      for (int i = std::max(0, ix - reach); i <= std::min(w - 1, ix + reach); ++i) {
        const float r2 = (static_cast<float>(i) - x) * (static_cast<float>(i) - x) +
                         (static_cast<float>(j) - y) * (static_cast<float>(j) - y);
        const float t = s.power * std::exp(-r2 / (2 * s.size * s.size));
        if (t > 0.004F) {
          std::uint32_t& d = out.pixels[static_cast<std::size_t>(j) * static_cast<std::size_t>(w) + static_cast<std::size_t>(i)];
          d = add_light(d, s.colour, t);
        }
      }
    }
  }
}

}  // namespace

void vfx_sky(Image8& window, const Pane& pane, const SkyView& view) {
  HdCanvas* hd = window.hd();
  const Box box = twin_box(window, pane);
  if (hd == nullptr || box.x1 <= box.x0 || box.y1 <= box.y0 || !(view.focal > 0)) {
    return;
  }
  static Sky sky = make_sky(0);
  static Picture last;
  if (sky.seed != view.seed) {
    sky = make_sky(view.seed);
  }
  const std::uint32_t index = bright_index(hd->colors());
  const bool same = last.view == view && last.index == index && last.box.x0 == box.x0 && last.box.y0 == box.y0 &&
                    last.box.x1 == box.x1 && last.box.y1 == box.y1 && !last.pixels.empty();
  if (!same) {
    last.view = view;
    last.box = box;
    last.index = index;
    paint(last, sky, pane.x0, pane.y0);
  }
  const int w = box.x1 - box.x0;
  parallel_for((box.y1 - box.y0 + 63) / 64, [&](int part) {
    for (int y = part * 64; y < std::min(box.y1 - box.y0, (part + 1) * 64); ++y) {
      std::copy_n(last.pixels.begin() + static_cast<std::ptrdiff_t>(y) * w, w, hd->row(box.y0 + y) + box.x0);
    }
  });
  hd->touch(box.x0 / K, box.y0 / K, (box.x1 - 1) / K, (box.y1 - 1) / K);
}

void vfx_shine(Image8& window, const Pane& pane, const Shape& shape, int x, int y, float radius) {
  HdCanvas* hd = window.hd();
  if (hd == nullptr || !shape.hd || shape.empty() || !(radius > 0)) {
    return;
  }
  // The sun's colour: the mean of its picture, as bright as it can be.
  const std::shared_ptr<HdFrame> f = shape.hd->frame(shape, hd->colors());
  const HdFrame& small = f->mip(5);
  Colour c{};
  for (std::size_t i = 0; i < small.pixels.size(); ++i) {
    const float a = small.alpha.empty() ? 1.0F : static_cast<float>(small.alpha[i]) / 255.0F;
    for (std::size_t k = 0; k < 3; ++k) {
      c[k] += a * static_cast<float>((small.pixels[i] >> (16 - 8 * k)) & 255U);
    }
  }
  const float most = std::max({c[0], c[1], c[2], 1.0F});
  for (float& v : c) {
    v *= 255.0F / most;
  }
  const Box box = twin_box(window, pane);
  const float mx = static_cast<float>((pane.x0 + x) * K) + (K - 1) / 2.0F;
  const float my = static_cast<float>((pane.y0 + y) * K) + (K - 1) / 2.0F;
  const float r = radius * K;
  const int x0 = std::max(box.x0, static_cast<int>(mx - r));
  const int x1 = std::min(box.x1, static_cast<int>(mx + r) + 1);
  const int y0 = std::max(box.y0, static_cast<int>(my - r));
  const int y1 = std::min(box.y1, static_cast<int>(my + r) + 1);
  if (x1 <= x0 || y1 <= y0) {
    return;
  }
  // By the square of the distance, so that no root is needed for a pixel.
  constexpr int kSteps = 1024;
  std::array<float, kSteps + 1> light{};
  for (int i = 0; i <= kSteps; ++i) {
    const float q = std::sqrt(static_cast<float>(i) / kSteps);
    const float end = 1 - q;
    light[static_cast<std::size_t>(i)] = (0.30F * std::exp(-q * 9.0F) + 0.10F * std::exp(-q * 3.2F)) * end * end * (1 + 2 * q);
  }
  parallel_for((y1 - y0 + kRows - 1) / kRows, [&](int part) {
    for (int j = y0 + part * kRows; j < std::min(y1, y0 + (part + 1) * kRows); ++j) {
      std::uint32_t* d = hd->row(j);
      const DitherRow& grain = dither_row(j);
      const float dy = (static_cast<float>(j) - my) / r;
      for (int i = x0; i < x1; ++i) {
        const float dx = (static_cast<float>(i) - mx) / r;
        const float q2 = dx * dx + dy * dy;
        if (q2 >= 1) {
          continue;
        }
        const float t = light[static_cast<std::size_t>(q2 * kSteps)];
        const float off = grain[static_cast<std::size_t>(i % kDither)];
        const std::uint32_t p = d[i];
        const auto one = [&](unsigned shift, std::size_t k) {
          const float v = static_cast<float>((p >> shift) & 255U) + c[k] * t + off;
          return static_cast<std::uint32_t>(std::min(255.0F, v)) << shift;
        };
        d[i] = (p & 0xff000000U) | one(16, 0) | one(8, 1) | one(0, 2);
      }
    }
  });
  hd->touch(x0 / K, y0 / K, (x1 - 1) / K, (y1 - 1) / K);
}

}  // namespace oa
