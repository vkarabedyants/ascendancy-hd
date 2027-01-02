oa_add_module(oa_gfx
  SOURCES
    font.cpp
    gsystem.cpp
    # The drawing functions on the HD twin.
    hd_draw.cpp
    hd_globe.cpp
    hd_light.cpp
    hd_sky.cpp
    vfx.cpp
    # The polygon rasterizers and the scaled shape draw.
    vfx_poly.cpp
  DEPS oa_core oa_assets)
