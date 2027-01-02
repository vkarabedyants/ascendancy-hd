// Light in the HD twin: the sun's on what flies around it, the air of planets
// and the glow of lines, in the twin only:
// the original has each planet and ship in one picture, lit from the upper
// right wherever the sun is. Without a twin these do nothing.
#pragma once

#include <array>
#include <cstdint>

#include "assets/shp.h"
#include "core/image.h"
#include "gfx/vfx.h"

namespace oa {

struct HdFrame;
struct HdSpin;

// Red, green, blue.
using HdColour = std::array<float, 3>;

// The sun's light on one picture. Positions are in twin pixels.
struct HdLight {
  // A ball (a planet) has a day and a night side; a ship only gets lighter
  // towards the sun.
  bool ball = true;
  float cx = 0;
  float cy = 0;
  float radius = 1;
  // The unit vector to the sun: right, down, away from the viewer.
  HdColour to_sun{0, 0, -1};
  // The colour of its light, 0..1.
  HdColour sun{1, 1, 1};
  // How the ball is turned (`gfx/hd_globe.h`); null: as its picture has it.
  const HdSpin* spin = nullptr;

  // How much of the day there is where the ball's surface faces `facing`
  // (the cosine to the sun), 0..1.
  static float day(float facing);
  // The colour `c` of the picture at twin pixel (x, y), lit.
  std::uint32_t operator()(std::uint32_t c, int x, int y) const;
  // The colour `c` of a ball with no light painted on it, lit, at the place
  // (dx, dy) from its middle and `dz` towards the viewer, in its radii.
  std::uint32_t lit(std::uint32_t c, float dx, float dy, float dz) const;
};

// While it lives, the scaled pictures drawn in `window`'s twin are lit.
class HdLit {
 public:
  HdLit(Image8& window, const HdLight* light);
  ~HdLit();
  HdLit(const HdLit&) = delete;
  HdLit& operator=(const HdLit&) = delete;

 private:
  HdCanvas* hd_;
};

// The colour of a picture as a whole, its strongest part 1; white without a
// twin.
HdColour vfx_colour_of(const Image8& window, const Shape& shape);

// The disc a ball's picture is: its middle from the hotspot's pixel and its
// radius, in screen pixels at the picture's own size.
struct HdDisc {
  float x = 0;
  float y = 0;
  float radius = 0;
};
HdDisc vfx_disc_of(const Image8& window, const Shape& shape);
// The same of its HD picture, from the picture's corner, in its pixels.
HdDisc hd_disc_of(const HdFrame& f);

// The air around the ball `light` is on: the glow of its edge on the day
// side. `strength` 0..1.
void vfx_air(Image8& window, const Pane& pane, const HdLight& light, const HdColour& colour, float strength);

// The same with the air a planet of this picture would have: between its colour
// and blue; a grey world has none.
void vfx_air_of(Image8& window, const Pane& pane, const HdLight& light, const Shape& shape);

// The glow around the line (x0, y0)-(x1, y1) of `pane`, in `color`: out to
// `reach` screen pixels, `power` 0..1 on the line itself.
void vfx_glow_line(Image8& window, const Pane& pane, int x0, int y0, int x1, int y1, std::uint8_t color, float reach,
                   float power);

// Darkens the twin behind a text at (x0, y0)-(x1, y1) of `pane`, softly out to
// `soft` screen pixels around: `amount` 0..1 of the light is gone.
void vfx_dim(Image8& window, const Pane& pane, int x0, int y0, int x1, int y1, float soft, float amount);

// The glowing trail of a ship on its way from `from` to `to`, where it is now:
// screen pixels of `pane`, each end's half width in the same and its power
// 0..1. White-hot in the middle, `color` around.
struct HdTrailEnd {
  float x = 0;
  float y = 0;
  float half = 0;
  float power = 0;
};
void vfx_trail(Image8& window, const Pane& pane, const HdTrailEnd& from, const HdTrailEnd& to, std::uint8_t color);

// The lights of `count` towns on the ball's night side, the same ones for
// the same `seed`; they turn with it, and the clouds hide some.
void vfx_towns(Image8& window, const Pane& pane, const HdLight& light, std::uint32_t seed, int count);

}  // namespace oa
