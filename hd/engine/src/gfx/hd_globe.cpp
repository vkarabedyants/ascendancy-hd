#include "gfx/hd_globe.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "assets/hd_store.h"
#include "core/hd_canvas.h"
#include "core/parallel.h"
#include "gfx/hd_noise.h"

namespace oa {

namespace {

constexpr int kRows = 16;
constexpr float kPi = std::numbers::pi_v<float>;
// The part of the picture that goes around, and how wide its ends melt into
// each other.
constexpr float kSpan = 2 * kPi / 3;
constexpr float kMelt = 2 * kPi / 9;
constexpr int kRepeats = 3;
// The outermost ring of a picture is soft: it is not laid out.
constexpr float kInner = 0.975F;

double d(float v) { return static_cast<double>(v); }

// The angle whose sine is `s`, as a part of the whole way round.
float turn_of(float s) {
  constexpr int kSteps = 2048;
  static const std::array<float, kSteps + 2> table = [] {
    std::array<float, kSteps + 2> t{};
    for (int i = 0; i <= kSteps + 1; ++i) {
      // Even steps of the square root of what is left: it is steep at the end.
      const float left = static_cast<float>(i) / kSteps;
      t[static_cast<std::size_t>(i)] = std::asin(std::clamp(1 - left * left, -1.0F, 1.0F)) / (2 * kPi);
    }
    return t;
  }();
  const float at = std::sqrt(std::max(0.0F, 1 - std::min(std::abs(s), 1.0F))) * kSteps;
  const auto i = static_cast<std::size_t>(at);
  const float v = std::lerp(table[i], table[i + 1], at - static_cast<float>(i));
  return s < 0 ? -v : v;
}

float ramp(float from, float to, float v) {
  const float t = std::clamp((v - from) / (to - from), 0.0F, 1.0F);
  return t * t * (3 - 2 * t);
}

// --- The clouds: one sky for all planets, each sees another side of it.

struct Sky {
  int width = 0;
  int height = 0;
  std::vector<std::uint8_t> thick;  // even: as many pixels of each value
};

std::vector<Sky> make_sky() {
  constexpr int kWidth = 1536;
  constexpr int kHeight = 768;
  std::vector<float> raw(static_cast<std::size_t>(kWidth) * kHeight);
  parallel_for(kHeight / kRows, [&](int part) {
    for (int y = part * kRows; y < (part + 1) * kRows; ++y) {
      const float h = (static_cast<float>(y) + 0.5F) * 2 / kHeight - 1;
      const float round = std::sqrt(1 - h * h);
      for (int x = 0; x < kWidth; ++x) {
        const float a = (static_cast<float>(x) + 0.5F) * 2 * kPi / kWidth;
        const noise::Vec p = {round * std::cos(a) * 2.3F + 4, h * 3.6F + 9, round * std::sin(a) * 2.3F + 2};
        // Winds: the noise is pulled about by a slower one.
        const float wx = noise::clouds(p, 11, 3) - 0.45F;
        const float wy = noise::clouds({p.x + 5.2F, p.y, p.z + 1.3F}, 23, 3) - 0.45F;
        const noise::Vec q = {p.x + 1.9F * wx, p.y + 0.8F * wy, p.z + 1.9F * wy};
        raw[static_cast<std::size_t>(y) * kWidth + static_cast<std::size_t>(x)] = noise::clouds(q, 37, 6);
      }
    }
  });
  // Evened out, so that "a third under clouds" is a third.
  constexpr std::size_t kBins = 4096;
  std::vector<std::uint32_t> below(kBins + 1);
  const auto bin = [](float v) { return static_cast<std::size_t>(std::clamp(v, 0.0F, 0.9999F) * kBins); };
  for (const float v : raw) {
    ++below[bin(v) + 1];
  }
  for (std::size_t i = 1; i <= kBins; ++i) {
    below[i] += below[i - 1];
  }
  std::vector<Sky> out(1);
  out[0] = {kWidth, kHeight, std::vector<std::uint8_t>(raw.size())};
  for (std::size_t i = 0; i < raw.size(); ++i) {
    out[0].thick[i] = static_cast<std::uint8_t>(255.0 * below[bin(raw[i]) + 1] / static_cast<double>(raw.size()));
  }
  while (out.back().width > 96) {
    const Sky& s = out.back();
    Sky m{s.width / 2, s.height / 2, {}};
    m.thick.resize(static_cast<std::size_t>(m.width) * static_cast<std::size_t>(m.height));
    for (int y = 0; y < m.height; ++y) {
      const std::uint8_t* a = s.thick.data() + static_cast<std::size_t>(y) * 2 * static_cast<std::size_t>(s.width);
      const std::uint8_t* b = a + s.width;
      for (int x = 0; x < m.width; ++x, a += 2, b += 2) {
        m.thick[static_cast<std::size_t>(y) * static_cast<std::size_t>(m.width) + static_cast<std::size_t>(x)] =
            static_cast<std::uint8_t>((a[0] + a[1] + b[0] + b[1] + 2) / 4);
      }
    }
    out.push_back(std::move(m));
  }
  return out;
}

const Sky& sky(float radius) {
  static const std::vector<Sky> all = make_sky();
  std::size_t i = 0;
  while (i + 1 < all.size() && static_cast<float>(all[i + 1].width) >= 2 * kPi * radius) {
    ++i;
  }
  return all[i];
}

// Where between four pixels of a picture that closes upon itself from left to
// right `turn` (any number) and `height` are.
struct Between {
  std::size_t at00;
  std::size_t at01;
  std::size_t at10;
  std::size_t at11;
  std::uint32_t fu;
  std::uint32_t fv;
};
Between between(int width, int height, float turn, float h) {
  float u = (turn - std::floor(turn)) * static_cast<float>(width) - 0.5F;
  if (u < 0) {
    u += static_cast<float>(width);
  }
  const float v = std::clamp((h + 1) * 0.5F * static_cast<float>(height) - 0.5F, 0.0F, static_cast<float>(height - 1));
  const int u0 = std::min(static_cast<int>(u), width - 1);
  const int u1 = u0 + 1 == width ? 0 : u0 + 1;
  const int v0 = static_cast<int>(v);
  const int v1 = std::min(v0 + 1, height - 1);
  const auto at = [&](int x, int y) { return static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x); };
  return {at(u0, v0), at(u1, v0), at(u0, v1), at(u1, v1), static_cast<std::uint32_t>((u - static_cast<float>(u0)) * 256.0F),
          static_cast<std::uint32_t>((v - static_cast<float>(v0)) * 256.0F)};
}

std::uint32_t mix(std::uint32_t a, std::uint32_t b, std::uint32_t t) {
  const std::uint32_t rb = ((a & 0xff00ffU) * (256 - t) + (b & 0xff00ffU) * t) >> 8;
  const std::uint32_t g = ((a & 0xff00U) * (256 - t) + (b & 0xff00U) * t) >> 8;
  return ((t < 128 ? a : b) & 0xff000000U) | (rb & 0xff00ffU) | (g & 0xff00U);
}

// How much of the clouds' thickness is seen: `even` is that of `Sky`.
float cover(float even, float clouds) { return clouds > 0 ? 0.60F * ramp(1 - clouds - 0.14F, 1 - clouds + 0.50F, even) : 0.0F; }

float thickness(const Sky& s, float turn, float height) {
  const Between b = between(s.width, s.height, turn, height);
  const std::uint32_t top = s.thick[b.at00] * (256 - b.fu) + s.thick[b.at01] * b.fu;
  const std::uint32_t low = s.thick[b.at10] * (256 - b.fu) + s.thick[b.at11] * b.fu;
  return static_cast<float>(top * (256 - b.fv) + low * b.fv) / (65536.0F * 255.0F);
}

// --- The ground.

using Four = std::array<double, 4>;

// Solves `m` * x = `v`, a symmetric matrix of sums.
Four solve(std::array<Four, 4> m, Four v) {
  for (std::size_t i = 0; i < 4; ++i) {
    m[i][i] += 1e-6;
    for (std::size_t k = i + 1; k < 4; ++k) {
      const double by = m[k][i] / m[i][i];
      for (std::size_t j = i; j < 4; ++j) {
        m[k][j] -= by * m[i][j];
      }
      v[k] -= by * v[i];
    }
  }
  Four x{};
  for (std::size_t i = 4; i-- > 0;) {
    double sum = v[i];
    for (std::size_t j = i + 1; j < 4; ++j) {
      sum -= m[i][j] * x[j];
    }
    x[i] = sum / m[i][i];
  }
  return x;
}

// The picture's colour at (x, y), between its pixels.
std::uint32_t pick(const HdFrame& f, float x, float y) {
  const float u = std::clamp(x - 0.5F, 0.0F, static_cast<float>(f.width - 1));
  const float v = std::clamp(y - 0.5F, 0.0F, static_cast<float>(f.height - 1));
  const int u0 = static_cast<int>(u);
  const int v0 = static_cast<int>(v);
  const auto at = [&](int i, int j) {
    return f.pixels[static_cast<std::size_t>(std::min(j, f.height - 1)) * static_cast<std::size_t>(f.width) +
                    static_cast<std::size_t>(std::min(i, f.width - 1))];
  };
  const auto fu = static_cast<std::uint32_t>((u - static_cast<float>(u0)) * 256.0F);
  const auto fv = static_cast<std::uint32_t>((v - static_cast<float>(v0)) * 256.0F);
  return mix(mix(at(u0, v0), at(u0 + 1, v0), fu), mix(at(u0, v0 + 1), at(u0 + 1, v0 + 1), fu), fv);
}

// The red, green and blue of `c`.
std::array<float, 3> parts(std::uint32_t c) {
  return {static_cast<float>((c >> 16) & 255U), static_cast<float>((c >> 8) & 255U), static_cast<float>(c & 255U)};
}
std::uint32_t join(std::uint32_t index, const std::array<float, 3>& c) {
  const auto part = [&](std::size_t k, unsigned shift) { return static_cast<std::uint32_t>(std::clamp(c[k], 0.0F, 255.0F)) << shift; };
  return (index & 0xff000000U) | part(0, 16) | part(1, 8) | part(2, 0);
}

// A planet's picture without the light painted into it.
class Ground {
 public:
  explicit Ground(const HdFrame& f) : f_(f), disc_(hd_disc_of(f)), r_(disc_.radius * kInner) {
    // That light is bright on one side and in the middle: for each colour the
    // sum of its directions that fits the picture best.
    std::array<Four, 4> sums{};
    std::array<Four, 3> values{};
    std::array<double, 3> mean{};
    double count = 0;
    for (int y = 0; y < f.height; y += 2) {
      for (int x = 0; x < f.width; x += 2) {
        const float dx = (static_cast<float>(x) + 0.5F - disc_.x) / r_;
        const float dy = (static_cast<float>(y) + 0.5F - disc_.y) / r_;
        const float q = dx * dx + dy * dy;
        if (q >= 0.98F) {
          continue;
        }
        const std::array<float, 3> c =
            parts(f.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(f.width) + static_cast<std::size_t>(x)]);
        const Four way = {1, d(dx), d(dy), std::sqrt(1 - d(q))};
        for (std::size_t i = 0; i < 4; ++i) {
          for (std::size_t j = 0; j < 4; ++j) {
            sums[i][j] += way[i] * way[j];
          }
          for (std::size_t k = 0; k < 3; ++k) {
            values[k][i] += way[i] * d(c[k]);
          }
        }
        for (std::size_t k = 0; k < 3; ++k) {
          mean[k] += d(c[k]);
        }
        ++count;
      }
    }
    for (std::size_t k = 0; k < 3; ++k) {
      painted_[k] = solve(sums, values[k]);
      usual_[k] = static_cast<float>(mean[k] / std::max(count, 1.0)) + 1;
    }
  }

  float radius() const { return r_; }
  // At `turn` (radians) from the picture's middle and `h` down.
  std::uint32_t at(float turn, float h) const {
    const float round = std::sqrt(std::max(0.0F, 1 - h * h));
    const float dx = round * std::sin(turn);
    const float dz = round * std::cos(turn);
    const std::uint32_t own = pick(f_, disc_.x + dx * r_, disc_.y + h * r_);
    std::array<float, 3> c = parts(own);
    for (std::size_t k = 0; k < 3; ++k) {
      const Four& p = painted_[k];
      const auto was = static_cast<float>(p[0] + p[1] * d(dx) + p[2] * d(h) + p[3] * d(dz));
      // As bright as the lit side was under a light from the front.
      c[k] *= 0.80F * usual_[k] / std::clamp(was, usual_[k] * 0.38F, usual_[k] * 2.0F);
    }
    return join(own, c);
  }

 private:
  const HdFrame& f_;
  HdDisc disc_;
  float r_;
  std::array<Four, 3> painted_{};
  std::array<float, 3> usual_{};
};

std::vector<HdGlobe> make_globe(const HdFrame& f) {
  const Ground ground(f);
  const float r = ground.radius();
  std::vector<HdGlobe> out(1);
  HdGlobe& g = out[0];
  g.height = std::max(16, static_cast<int>(r / 8) * 16);
  g.width = std::max(16, static_cast<int>(r * kSpan / 16) * 16);
  g.pixels.resize(static_cast<std::size_t>(g.width) * static_cast<std::size_t>(g.height));
  const auto height_of = [&](int y) { return (static_cast<float>(y) + 0.5F) * 2 / static_cast<float>(g.height) - 1; };

  // How much brighter one end is than the other, by height: the whole picture
  // is sloped against it, or the seam would show.
  constexpr int kSteps = 24;
  std::array<std::array<float, 3>, kSteps> slope{};
  for (int i = 0; i < kSteps; ++i) {
    std::array<float, 3> left{};
    std::array<float, 3> right{};
    for (int y = 0; y < g.height; y += 3) {
      const float away = (height_of(y) - ((static_cast<float>(i) + 0.5F) * 2 / kSteps - 1)) / 0.22F;
      const float weight = std::exp(-away * away);
      for (int x = -8; x <= 8; ++x) {
        const float in = static_cast<float>(x) / 16 * kMelt;
        const std::array<float, 3> a = parts(ground.at(in + kSpan / 2, height_of(y)));
        const std::array<float, 3> b = parts(ground.at(in - kSpan / 2, height_of(y)));
        for (std::size_t k = 0; k < 3; ++k) {
          right[k] += weight * a[k];
          left[k] += weight * b[k];
        }
      }
    }
    for (std::size_t k = 0; k < 3; ++k) {
      slope[static_cast<std::size_t>(i)][k] = std::clamp(std::log((left[k] + 1) / (right[k] + 1)), -1.3F, 1.3F);
    }
  }

  parallel_for((g.height + kRows - 1) / kRows, [&](int part) {
    for (int y = part * kRows; y < std::min(g.height, (part + 1) * kRows); ++y) {
      const float h = height_of(y);
      const float s = std::clamp((h + 1) * kSteps / 2 - 0.5F, 0.0F, kSteps - 1.001F);
      const auto s0 = static_cast<std::size_t>(s);
      std::array<float, 3> sloped{};
      for (std::size_t k = 0; k < 3; ++k) {
        sloped[k] = std::lerp(slope[s0][k], slope[s0 + 1][k], s - static_cast<float>(s0));
      }
      const auto even = [&](float turn) {
        const std::uint32_t own = ground.at(turn, h);
        std::array<float, 3> c = parts(own);
        for (std::size_t k = 0; k < 3; ++k) {
          c[k] *= std::exp(sloped[k] * turn / kSpan);
        }
        return join(own, c);
      };
      for (int x = 0; x < g.width; ++x) {
        const float turn = ((static_cast<float>(x) + 0.5F) / static_cast<float>(g.width) - 0.5F) * kSpan;
        std::uint32_t c = even(turn);
        // Near an end the other one shows through, along a ragged line.
        const float in = (turn > 0 ? turn - kSpan / 2 : turn + kSpan / 2) / kMelt;  // -0.5..0.5
        if (std::abs(in) < 0.5F) {
          const float rag = noise::clouds({in * 3, h * 3.5F, 3.7F}, 5, 5) - 0.46F;
          const float right = ramp(-0.16F, 0.16F, in + 1.7F * rag * (1 - 4 * in * in));
          const float share = turn > 0 ? right : 1 - right;
          if (share > 0) {
            c = mix(c, even(turn > 0 ? turn - kSpan : turn + kSpan), static_cast<std::uint32_t>(share * 256.0F));
          }
        }
        g.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(g.width) + static_cast<std::size_t>(x)] = c;
      }
    }
  });
  while (out.back().height >= 32 && out.back().width >= 32) {
    const HdGlobe& s = out.back();
    HdGlobe m{s.width / 2, s.height / 2, {}};
    m.pixels.resize(static_cast<std::size_t>(m.width) * static_cast<std::size_t>(m.height));
    for (int y = 0; y < m.height; ++y) {
      const std::uint32_t* a = s.pixels.data() + static_cast<std::size_t>(y) * 2 * static_cast<std::size_t>(s.width);
      const std::uint32_t* b = a + s.width;
      for (int x = 0; x < m.width; ++x, a += 2, b += 2) {
        m.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(m.width) + static_cast<std::size_t>(x)] =
            mix(mix(a[0], a[1], 128), mix(b[0], b[1], 128), 128);
      }
    }
    out.push_back(std::move(m));
  }
  return out;
}

}  // namespace

HdSpin hd_spin_of(int index, int type, std::uint32_t ticks) {
  // Clouds by the kind of world, `static.txt` 46-56: none on a husk, sand
  // over the mineral ones. Some have their own in the picture.
  struct Kind {
    float clouds;
    HdColour colour;
  };
  constexpr HdColour kWater = {0.62F, 0.65F, 0.68F};
  static constexpr std::array<Kind, 11> kKinds = {{{0, kWater},
                                                   {0.30F, {0.42F, 0.37F, 0.32F}},
                                                   {0.38F, {0.66F, 0.63F, 0.56F}},
                                                   {0.40F, kWater},
                                                   {0.28F, {0.68F, 0.58F, 0.44F}},
                                                   {0.26F, {0.66F, 0.46F, 0.34F}},
                                                   {0.22F, kWater},
                                                   {0.34F, kWater},
                                                   {0.34F, {0.60F, 0.60F, 0.70F}},
                                                   {0.36F, {0.58F, 0.64F, 0.62F}},
                                                   {0.30F, {0.64F, 0.57F, 0.52F}}}};
  const auto pick = [&](int salt) { return d(noise::lattice(index, type, salt, 977)); };
  const double seconds = ticks / 100.0;
  const double day = 95 + 75 * pick(1);
  HdSpin spin;
  const double turned = seconds / day + pick(2);
  const double drifted = turned + seconds / (day * 3.2) + pick(3);
  spin.ground = turned - std::floor(turned);
  spin.sky = drifted - std::floor(drifted);
  spin.tilt = static_cast<float>(0.50 * (pick(4) - 0.5));
  spin.south = pick(5) < 0.5;
  if (type >= 0 && type < static_cast<int>(kKinds.size())) {
    spin.clouds = kKinds[static_cast<std::size_t>(type)].clouds;
    spin.cloud = kKinds[static_cast<std::size_t>(type)].colour;
  }
  return spin;
}

HdColour hd_spot(const HdSpin& spin, float turn, float height) {
  const float a = (turn + static_cast<float>(spin.ground)) * 2 * kPi;
  const float round = std::sqrt(std::max(0.0F, 1 - height * height));
  const float x = round * std::sin(a);
  return {x * std::cos(spin.tilt) - height * std::sin(spin.tilt), x * std::sin(spin.tilt) + height * std::cos(spin.tilt),
          round * std::cos(a)};
}

float hd_clouds_at(const HdSpin& spin, float turn, float height) {
  return spin.clouds > 0 ? cover(thickness(sky(60), turn + static_cast<float>(spin.ground - spin.sky), spin.south ? -height : height), spin.clouds) : 0;
}

void vfx_planet_draw(Image8& window, const Pane& pane, const Shape& shape, int x, int y, int index, int type,
                     std::uint32_t ticks) {
  if (window.hd() == nullptr) {
    vfx_shape_draw(window, pane, shape, x, y);
    return;
  }
  const HdSpin spin = hd_spin_of(index, type, ticks);
  const HdDisc disc = vfx_disc_of(window, shape);
  const HdLight light{.cx = (static_cast<float>(pane.x0 + x) + 0.5F + disc.x) * kHdScale,
                      .cy = (static_cast<float>(pane.y0 + y) + 0.5F + disc.y) * kHdScale,
                      .radius = std::max(1.0F, disc.radius * kHdScale),
                      .to_sun = {0.50F, -0.42F, -0.757F},
                      .spin = &spin};
  {
    const HdLit lit(window, &light);
    vfx_shape_draw(window, pane, shape, x, y);
  }
  vfx_air_of(window, pane, light, shape);
}

const std::vector<HdGlobe>& hd_globe_of(HdFrame& f) {
  if (!f.globe) {
    f.globe = std::make_shared<const std::vector<HdGlobe>>(make_globe(f));
  }
  return *f.globe;
}

void hd_globe_draw(HdCanvas& hd, int x0, int y0, int x1, int y1, HdFrame& f, const HdLight& light) {
  const HdSpin& spin = *light.spin;
  const std::vector<HdGlobe>& sizes = hd_globe_of(f);
  const float r = light.radius;
  std::size_t size = 0;
  while (size + 1 < sizes.size() && static_cast<float>(sizes[size + 1].height) >= 1.6F * r) {
    ++size;
  }
  const HdGlobe& g = sizes[size];
  const Sky* const above = spin.clouds > 0 ? &sky(r) : nullptr;
  const auto inside = [](float v, int low, int high) {
    return static_cast<int>(std::clamp(v, static_cast<float>(low), static_cast<float>(high)));
  };
  x0 = inside(light.cx - r - 1, x0, x1);
  x1 = inside(light.cx + r + 2, x0, x1);
  y0 = inside(light.cy - r - 1, y0, y1);
  y1 = inside(light.cy + r + 2, y0, y1);
  if (x0 >= x1 || y0 >= y1) {
    return;
  }
  const float cos = std::cos(spin.tilt);
  const float sin = std::sin(spin.tilt);
  const auto ground = static_cast<float>(spin.ground);
  const auto drift = static_cast<float>(spin.sky);
  const auto part = [](float v, unsigned shift) { return static_cast<std::uint32_t>(v * 255.0F) << shift; };
  const std::uint32_t white = part(spin.cloud[0], 16) | part(spin.cloud[1], 8) | part(spin.cloud[2], 0);
  parallel_for((y1 - y0 + kRows - 1) / kRows, [&](int band) {
    for (int y = y0 + band * kRows; y < std::min(y1, y0 + (band + 1) * kRows); ++y) {
      std::uint32_t* const row = hd.row(y);
      float dy = (static_cast<float>(y) + 0.5F - light.cy) / r;
      const float wide = (1 + 1 / r) * (1 + 1 / r) - dy * dy;
      if (wide <= 0) {
        continue;
      }
      const float half = std::sqrt(wide) * r + 1;
      const int from = std::max(x0, static_cast<int>(light.cx - half));
      const int to = std::min(x1, static_cast<int>(light.cx + half) + 1);
      for (int x = from; x < to; ++x) {
        float dx = (static_cast<float>(x) + 0.5F - light.cx) / r;
        float ey = dy;
        const float q = dx * dx + dy * dy;
        float dz = 0;
        std::uint32_t solid = 256;
        if (q < 1) {
          dz = std::sqrt(1 - q);
        }
        if (q > (1 - 1 / r) * (1 - 1 / r)) {  // the edge
          const float far = std::sqrt(q);
          const float covered = (1 - far) * r + 0.5F;
          if (covered <= 0) {
            continue;
          }
          solid = static_cast<std::uint32_t>(std::min(covered, 1.0F) * 256.0F);
          if (far > 1) {
            dx /= far;
            ey /= far;
          }
        }
        // The place on the upright ball.
        const float bx = dx * cos + ey * sin;
        const float by = std::clamp(ey * cos - dx * sin, -1.0F, 1.0F);
        const float round = std::sqrt(std::max(1e-6F, 1 - by * by));
        const float turn = turn_of(bx / round);
        const Between b = between(g.width, g.height, (turn - ground) * kRepeats + 0.5F, by);
        std::uint32_t c = mix(mix(g.pixels[b.at00], g.pixels[b.at01], b.fu), mix(g.pixels[b.at10], g.pixels[b.at11], b.fu), b.fv);
        if (above != nullptr) {
          const float over = cover(thickness(*above, turn - drift, spin.south ? -by : by), spin.clouds);
          if (over > 0.004F) {
            c = mix(c, (c & 0xff000000U) | white, static_cast<std::uint32_t>(over * 256.0F));
          }
        }
        c = light.lit(c, dx, ey, dz);
        row[x] = solid >= 256 ? c : mix(row[x], c, solid);
      }
    }
  });
  hd.touch(x0 / kHdScale, y0 / kHdScale, (x1 - 1) / kHdScale, (y1 - 1) / kHdScale);
}

}  // namespace oa
