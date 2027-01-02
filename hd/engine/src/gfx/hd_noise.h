// Noise in space, of which the HD twin's gas and clouds are made.
#pragma once

#include <cmath>
#include <cstdint>

namespace oa::noise {

struct Vec {
  float x;
  float y;
  float z;
};

// A number in 0..1 of a lattice point.
inline float lattice(int x, int y, int z, std::uint32_t seed) {
  std::uint32_t h = seed ^ (static_cast<std::uint32_t>(x) * 0x8da6b343U) ^ (static_cast<std::uint32_t>(y) * 0xd8163841U) ^
                    (static_cast<std::uint32_t>(z) * 0xcb1ab31fU);
  h = (h ^ (h >> 13)) * 0x5bd1e995U;
  return static_cast<float>((h ^ (h >> 15)) & 0xffffU) / 65535.0F;
}

inline float smooth(Vec p, std::uint32_t seed) {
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
inline float clouds(Vec p, std::uint32_t seed, std::uint32_t sizes = 5) {
  float sum = 0;
  float part = 0.5F;
  for (std::uint32_t k = 0; k < sizes; ++k) {
    sum += part * smooth(p, seed + k * 101U);
    part *= 0.55F;
    p = {p.x * 2.1F + 7.3F, p.y * 2.1F + 1.9F, p.z * 2.1F + 4.1F};
  }
  return sum;
}

}  // namespace oa::noise
