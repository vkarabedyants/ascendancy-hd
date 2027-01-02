// Planets that turn, in the HD twin: the original has one picture of each.
// Its painted light is taken out, its middle is laid around the ball, over and
// over, and clouds drift above. The screen's 8-bit picture stays as it is.
#pragma once

#include <cstdint>
#include <vector>

#include "gfx/hd_light.h"

namespace oa {

struct HdFrame;

// How a planet looks at a moment. Turns are in 1/1 of the whole way round.
struct HdSpin {
  double ground = 0;
  double sky = 0;
  // How far its axis leans, in radians.
  float tilt = 0;
  // How much of it is under clouds, 0..1, and their colour, 0..1.
  float clouds = 0;
  bool south = false;  // the other half of their sky above
  HdColour cloud{0.90F, 0.93F, 0.96F};
};

// The spin of planet `index` of kind `type` (the game's numbers) `ticks`
// after the start.
HdSpin hd_spin_of(int index, int type, std::uint32_t ticks);

// Where on the ball, seen from the front, the place at `turn` round it and
// `height` (-1 top, 1 bottom) is now: right, down, towards the viewer.
HdColour hd_spot(const HdSpin& spin, float turn, float height);
// Draws the picture `shape` of planet `index` at (x, y) of `pane`, turned as in
// its system's view, under the light painted into the pictures. Without a twin
// just the picture.
void vfx_planet_draw(Image8& window, const Pane& pane, const Shape& shape, int x, int y, int index, int type,
                     std::uint32_t ticks);
// How thick the clouds are above it, 0..1.
float hd_clouds_at(const HdSpin& spin, float turn, float height);

// The picture of a planet laid out flat: `width` pixels for a third of the way
// round, which the next third repeats, and its heights in even steps.
struct HdGlobe {
  int width = 0;
  int height = 0;
  std::vector<std::uint32_t> pixels;  // 0xIIRRGGBB
};
// That of the picture `f` in sizes halved again and again; kept by it.
const std::vector<HdGlobe>& hd_globe_of(HdFrame& f);

// Draws the ball of `f` where `light` has it, turned as `light.spin` says, in
// the twin pixels (x0, y0)-(x1 - 1, y1 - 1).
void hd_globe_draw(HdCanvas& hd, int x0, int y0, int x1, int y1, HdFrame& f, const HdLight& light);

}  // namespace oa
