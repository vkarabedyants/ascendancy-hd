// What the HD twin shows behind the 3D views, where the original has plain
// black: far stars and the dim band of the galaxy, which turn with the
// camera, and the shine of a sun. Only the twin is drawn; without one these
// do nothing.
#pragma once

#include <array>
#include <cstdint>

#include "assets/shp.h"
#include "core/image.h"
#include "gfx/vfx.h"

namespace oa {

// A view of the sky: the camera's rotation (rows right, down, forward), its
// focal length and the view's middle in the pane, as for `project_point`.
struct SkyView {
  std::array<float, 9> rotation{1, 0, 0, 0, 1, 0, 0, 0, 1};
  float focal = 1;
  int cx = 0;
  int cy = 0;
  // Another sky for each.
  std::uint32_t seed = 0;

  bool operator==(const SkyView&) const = default;
};

// Fills `pane` with the sky. To be called when the pane has been wiped.
void vfx_sky(Image8& window, const Pane& pane, const SkyView& view);

// The light around a sun whose `shape` is drawn at (x, y) of `pane`, of
// `radius` screen pixels, in the sun's own colour.
void vfx_shine(Image8& window, const Pane& pane, const Shape& shape, int x, int y, float radius);

}  // namespace oa
