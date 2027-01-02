// The HD twin of the screen, the art pack and the translations of the
// engine's own texts. No game files needed.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "app/command_line.h"
#include "assets/hd_store.h"
#include "core/hd_canvas.h"
#include "core/image.h"
#include "gfx/hd_draw.h"
#include "gfx/hd_globe.h"
#include "gfx/hd_light.h"
#include "gfx/hd_sky.h"
#include "gfx/vfx.h"
#include "test_dirs.h"
#include "ui/hd_film.h"
#include "ui/options.h"
#include "ui/tr.h"

namespace oa {
namespace {

VgaPalette ramp() {
  VgaPalette p;
  for (std::size_t i = 0; i < p.dac.size(); ++i) {
    p.dac[i] = static_cast<std::uint8_t>((i / 3 + i % 3) % 64);
  }
  return p;
}

void put_u32(std::string& out, std::uint32_t v) {
  for (int k = 0; k < 4; ++k) {
    out.push_back(static_cast<char>((v >> (8 * k)) & 255U));
  }
}

void write_file(const std::filesystem::path& path, std::string_view text) {
  std::filesystem::create_directories(path.parent_path());
  std::ofstream(path, std::ios::binary) << text;
}

TEST_CASE("hd: the twin follows the 8-bit screen, which it does not change", "[hd]") {
  Image8 plain(64, 48);
  Image8 screen(64, 48);
  screen.enable_hd();
  screen.hd_canvas()->set_palette(ramp());
  const Pane pane{0, 0, 63, 47};
  for (Image8* image : {&plain, &screen}) {
    vfx_pane_wipe(*image, pane, 7);
    vfx_pane_wipe(*image, Pane{10, 5, 20, 12}, 33);
    vfx_line_draw(*image, pane, 2, 30, 60, 30, 90);
    image->set(40, 40, 120);
  }
  CHECK(std::ranges::equal(plain.pixels(), screen.pixels()));
  // Level lines and fills: each block has its pixel's colour.
  const HdCanvas& hd = *screen.hd_canvas();
  bool same = true;
  for (int y = 0; y < hd.height(); ++y) {
    for (int x = 0; x < hd.width(); ++x) {
      same = same && hd.row(y)[x] == hd.colors()[screen.at(x / kHdScale, y / kHdScale)];
    }
  }
  CHECK(same);
}

TEST_CASE("hd: a copied image has no twin, a moved one keeps it", "[hd]") {
  Image8 a(8, 8);
  a.enable_hd();
  const Image8 copy = a;
  CHECK(copy.hd_canvas() == nullptr);
  Image8 moved = std::move(a);
  CHECK(moved.hd_canvas() != nullptr);
}

TEST_CASE("hd: the twin fades with the palette", "[hd]") {
  HdCanvas hd(2, 1);
  const VgaPalette palette = ramp();
  hd.set_palette(palette);
  hd.fill_block(0, 0, 40);
  hd.fill_block(1, 0, 20);
  std::vector<std::uint32_t> out(static_cast<std::size_t>(hd.width()) * static_cast<std::size_t>(hd.height()));
  hd_through_dac(hd, palette, 0, hd.height(), out.data());
  CHECK((out[0] & 0xffffffU) == (hd.colors()[40] & 0xffffffU));
  hd_through_dac(hd, VgaPalette{}, 0, hd.height(), out.data());
  CHECK((out[0] & 0xffffffU) == 0);
  CHECK((out[4] & 0xffffffU) == 0);
}

TEST_CASE("hd: a film without HD pictures is shown from the 8-bit screen", "[hd]") {
  Image8 screen(16, 8);
  screen.enable_hd();
  HdCanvas& hd = *screen.hd_canvas();
  CHECK(hd.shown());
  CHECK(screen.hd() == &hd);
  hd.set_film(true);
  CHECK_FALSE(hd.shown());
  CHECK(screen.hd() == nullptr);
  VgaPalette target;
  target.dac.fill(40);
  hd.set_film_target(target, 240);
  CHECK(hd.shown());
  // Fully lit, half way, and the subtitles apart.
  CHECK(hd.shown_dac(target).dac[0] == 63);
  VgaPalette half = target;
  std::fill_n(half.dac.begin(), 240 * 3, std::uint8_t{20});
  CHECK(hd.shown_dac(half).dac[0] == 32);
  CHECK(hd.shown_dac(half).dac[3] == 63);
  hd.set_film(false);
  CHECK(hd.shown());
  CHECK(hd.shown_dac(half) == half);
}

TEST_CASE("hd: the pack's fonts serve the original's font and a longer translation's", "[hd]") {
  const test::TempDir dir("oa_hd");
  std::string font;
  put_u32(font, 3);
  put_u32(font, 2);
  put_u32(font, 0);
  put_u32(font, 8);
  const std::array<int, 3> widths = {1, 0, 2};
  for (const int w : widths) {
    font.push_back(static_cast<char>(w));
  }
  for (const int w : widths) {
    font.append(static_cast<std::size_t>(w) * 4 * 8, static_cast<char>(w * 50));
  }
  write_file(dir.path / "fonts" / "smfont.hdf", font);
  const HdStore store(dir.path);
  const auto whole = store.font("DATA\\SMFONT.FNT", 3, 2, {1, 0, 2});
  REQUIRE(whole);
  CHECK(whole->glyphs.size() == 3);
  CHECK(whole->glyphs[2].size() == 2 * 4 * 8);
  CHECK(whole->glyphs[2][5] == 100);
  const auto first = store.font("data\\smfont.fnt", 2, 2, {1, 0});
  REQUIRE(first);
  CHECK(first->glyphs.size() == 2);
  // Another font of that name.
  CHECK_FALSE(store.font("data\\smfont.fnt", 3, 2, {1, 1, 2}));
  CHECK_FALSE(store.font("data\\smfont.fnt", 3, 5, {1, 0, 2}));
  CHECK_FALSE(store.font("data\\bigfont.fnt", 3, 2, {1, 0, 2}));
}

// 12 x 8 pixels, black but for (5, 3) of (200, 100, 0), (5, 4) white,
// (0, 0) of (40, 20, 10) and (11, 7) of (2, 2, 2).
constexpr std::array<std::uint8_t, 86> kPng = {
    0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52, 0x00, 0x00,
    0x00, 0x0c, 0x00, 0x00, 0x00, 0x08, 0x08, 0x02, 0x00, 0x00, 0x00, 0x42, 0x86, 0x89, 0xa6, 0x00, 0x00, 0x00,
    0x1d, 0x49, 0x44, 0x41, 0x54, 0x78, 0xda, 0x63, 0xd0, 0x10, 0xe1, 0x62, 0x18, 0x38, 0x70, 0x22, 0x85, 0x08,
    0x45, 0xff, 0xff, 0xff, 0x67, 0x18, 0x50, 0xc0, 0xc4, 0xc4, 0x04, 0x00, 0x9e, 0xf3, 0x04, 0x76, 0xc1, 0xf0,
    0xe7, 0x81, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60, 0x82};

TEST_CASE("hd: explosions are light, with pictures between the frames", "[hd]") {
  std::string picture;
  for (const std::uint32_t v : {12U, 8U, 4U, 1U, static_cast<std::uint32_t>(kPng.size())}) {
    put_u32(picture, v);
  }
  picture.append(kPng.begin(), kPng.end());
  // One frame: its first and its third moment.
  std::string file = "OAHD";
  put_u32(file, 2);
  put_u32(file, kHdMoments);
  const auto size = static_cast<std::uint32_t>(picture.size());
  for (const std::uint32_t offset : {60U, 0U, 60U + size, 0U}) {
    put_u32(file, offset);
    put_u32(file, 0);
    put_u32(file, offset == 0 ? 0 : size);
  }
  const test::TempDir dir("oa_hd");
  write_file(dir.path / "frames" / "boom_shp.hdp", file + picture + picture);
  HdStore store(dir.path);
  CHECK(store.moments("boom_shp") == kHdMoments);
  CHECK(store.moments("other_shp") == 1);
  HdColors colors{};
  colors[7] = 0x07ffffffU;
  for (int moment = 0; moment < kHdMoments; ++moment) {
    const auto f = store.load("boom_shp", 0, 1, 1, {7}, colors, moment);
    REQUIRE(f->width == 12);
    REQUIRE(f->height == 8);
    CHECK(f->margin_x == 4);
    CHECK(f->margin_y == 2);
    // As opaque as it is bright, and over black the same picture.
    CHECK(f->alpha[3 * 12 + 5] == 250);
    CHECK(f->pixels[3 * 12 + 5] == 0x07cc6600U);
    CHECK(f->alpha[4 * 12 + 5] == 255);
    CHECK(f->alpha[0] == 50);
    CHECK(f->alpha[1] == 0);
    CHECK(f->alpha[7 * 12 + 11] == 0);
  }
  // A picture smaller than the frame is not one of it: the original's.
  const auto other = store.load("boom_shp", 0, 4, 4, std::vector<std::int16_t>(16, 7), colors);
  CHECK(other->width == 16);
  CHECK(other->margin_x == 0);
  CHECK(other->alpha.empty());
}

TEST_CASE("hd: a light with a body hides what is behind its dark parts", "[hd]") {
  // The body's opacity (zlib): 128 at (0, 0), 200 at (11, 7), 0 elsewhere.
  constexpr std::array<std::uint8_t, 13> kBody = {0x78, 0xda, 0x6b, 0x60, 0xa0, 0x29, 0x38, 0x01, 0x00, 0x31, 0x28, 0x01, 0x49};
  const test::TempDir dir("oa_hd");
  const auto write = [&](const char* name, std::size_t body) {
    std::string picture;
    for (const std::uint32_t v : {12U, 8U, 4U | 1U, 1U, static_cast<std::uint32_t>(kPng.size())}) {
      put_u32(picture, v);
    }
    picture.append(kPng.begin(), kPng.end());
    put_u32(picture, static_cast<std::uint32_t>(body));
    picture.append(kBody.begin(), kBody.begin() + static_cast<std::ptrdiff_t>(body));
    std::string file = "OAHD";
    for (const std::uint32_t v : {1U, 1U, 24U, 0U, static_cast<std::uint32_t>(picture.size())}) {
      put_u32(file, v);
    }
    write_file(dir.path / "frames" / name, file + picture);
  };
  write("sun_shp.hdp", kBody.size());
  write("cut_shp.hdp", kBody.size() / 2);
  HdStore store(dir.path);
  const auto f = store.load("sun_shp", 0, 1, 1, {7}, HdColors{});
  REQUIRE(f->width == 12);
  CHECK(f->margin_x == 4);
  CHECK(f->alpha[0] == 128);
  CHECK(f->alpha[1] == 0);
  CHECK(f->alpha[3 * 12 + 5] == 250);
  CHECK(f->alpha[7 * 12 + 11] == 200);
  CHECK((f->pixels[7 * 12 + 11] & 255U) <= 4);
  // Without the whole of it: the original's picture.
  CHECK(store.load("cut_shp", 0, 1, 1, {7}, HdColors{})->width == 4);
}

TEST_CASE("hd: the sky is drawn in its pane of the twin only", "[hd]") {
  Image8 plain(64, 48);
  Image8 screen(64, 48);
  screen.enable_hd();
  screen.hd_canvas()->set_palette(ramp());
  const Pane pane{8, 4, 55, 43};
  SkyView view{.focal = 40, .cx = 24, .cy = 20, .seed = 3};
  const auto draw = [&] {
    vfx_pane_wipe(screen, Pane{0, 0, 63, 47}, 0);
    vfx_sky(screen, pane, view);
    const HdCanvas& hd = *screen.hd_canvas();
    return std::vector<std::uint32_t>(hd.row(0), hd.row(0) + static_cast<std::ptrdiff_t>(hd.width()) * hd.height());
  };
  vfx_sky(plain, pane, view);  // no twin: nothing
  const std::vector<std::uint32_t> first = draw();
  CHECK(std::ranges::all_of(plain.pixels(), [](std::uint8_t v) { return v == 0; }));
  CHECK(std::ranges::equal(plain.pixels(), screen.pixels()));
  const std::uint32_t black = screen.hd_canvas()->colors()[0];
  bool outside = true;
  std::size_t lit = 0;
  for (std::size_t i = 0; i < first.size(); ++i) {
    const int x = static_cast<int>(i % (64 * kHdScale)) / kHdScale;
    const int y = static_cast<int>(i / (64 * kHdScale)) / kHdScale;
    if (x < pane.x0 || x > pane.x1 || y < pane.y0 || y > pane.y1) {
      outside = outside && first[i] == black;
    } else if ((first[i] & 0xffffffU) != 0) {
      ++lit;
    }
  }
  CHECK(outside);
  CHECK(lit > 100);
  // The same view is the same sky; a turned camera and another star's are not.
  CHECK(draw() == first);
  view.rotation = {0, 0, 1, 0, 1, 0, -1, 0, 0};
  CHECK(draw() != first);
  view.rotation = {1, 0, 0, 0, 1, 0, 0, 0, 1};
  CHECK(draw() == first);
  view.seed = 4;
  CHECK(draw() != first);
}

TEST_CASE("hd: the map's sky is gas without stars, gone behind its texts", "[hd]") {
  Image8 screen(64, 48);
  screen.enable_hd();
  screen.hd_canvas()->set_palette(ramp());
  const Pane pane{0, 0, 63, 47};
  const auto brightest = [&](bool stars, int clear_rows, int from_row) {
    vfx_pane_wipe(screen, pane, 0);
    vfx_sky(screen, pane, {.focal = 40, .cx = 32, .cy = 24, .seed = 3, .stars = stars, .gas = 2, .clear_rows = clear_rows});
    std::uint32_t most = 0;
    for (int y = from_row * kHdScale; y < screen.hd_canvas()->height(); ++y) {
      for (int x = 0; x < screen.hd_canvas()->width(); ++x) {
        most = std::max(most, (screen.hd_canvas()->row(y)[x] >> 8) & 255U);
      }
    }
    return most;
  };
  CHECK(brightest(true, 0, 0) > 120);
  const std::uint32_t gas = brightest(false, 0, 0);
  CHECK(gas > 2);
  CHECK(gas < 110);
  CHECK(brightest(false, 12, 40) <= 1);
}

TEST_CASE("hd: the sun lights a planet's near side, in the twin only", "[hd]") {
  const HdLight light{.ball = true, .cx = 100, .cy = 100, .radius = 50, .to_sun = {-1, 0, 0}};
  const auto green = [](std::uint32_t c) { return (c >> 8) & 255U; };
  const std::uint32_t grey = 0x42808080U;
  CHECK(green(light(grey, 60, 100)) > 128);
  CHECK(green(light(grey, 140, 100)) < 80);
  CHECK(green(light(grey, 140, 100)) > 20);  // its kind is still to be seen
  CHECK((light(grey, 60, 100) >> 24) == 0x42);
  CHECK(HdLight::day(-1) == 0);
  CHECK(HdLight::day(1) == 1);

  Image8 plain(64, 48);
  Image8 screen(64, 48);
  screen.enable_hd();
  screen.hd_canvas()->set_palette(ramp());
  const Pane pane{4, 4, 59, 43};
  vfx_pane_wipe(screen, Pane{0, 0, 63, 47}, 0);
  const HdLight ball{.ball = true, .cx = 20, .cy = 100, .radius = 40, .to_sun = {1, 0, 0}};
  vfx_air(screen, pane, ball, {0.5F, 0.7F, 1}, 1);
  vfx_towns(screen, pane, ball, 7, 300);
  CHECK(std::ranges::equal(plain.pixels(), screen.pixels()));
  const HdCanvas& hd = *screen.hd_canvas();
  std::size_t lit = 0;
  bool outside = false;
  for (int y = 0; y < hd.height(); ++y) {
    for (int x = 0; x < hd.width(); ++x) {
      if ((hd.row(y)[x] & 0xffffffU) != (hd.colors()[0] & 0xffffffU)) {
        ++lit;
        outside = outside || x < pane.x0 * kHdScale || y < pane.y0 * kHdScale || x >= (pane.x1 + 1) * kHdScale || y >= (pane.y1 + 1) * kHdScale;
      }
    }
  }
  CHECK(lit > 50);
  CHECK_FALSE(outside);
  {
    const HdLit lit_now(screen, &light);
    CHECK(hd.light() == &light);
  }
  CHECK(hd.light() == nullptr);
}

TEST_CASE("hd: a far line is the original's on the screen and fine in the twin", "[hd]") {
  Image8 plain(64, 48);
  Image8 screen(64, 48);
  screen.enable_hd();
  screen.hd_canvas()->set_palette(ramp());
  const Pane pane{4, 4, 59, 43};
  for (Image8* const s : {&plain, &screen}) {
    vfx_pane_wipe(*s, Pane{0, 0, 63, 47}, 0);
  }
  HdFarLine far{.a = {-20, 3.25F}, .b = {90, 30.5F}};
  for (HdFarLine::Look& look : far.looks) {
    look = {.colour = {0, 200, 0}, .cover = 1};
  }
  vfx_line_draw(plain, pane, -20, 3, 90, 31, 9);
  vfx_far_line_draw(screen, pane, -20, 3, 90, 31, 9, far);
  CHECK(std::ranges::equal(plain.pixels(), screen.pixels()));
  const HdCanvas& hd = *screen.hd_canvas();
  const int x = 30 * kHdScale;
  int across = 0;
  for (int y = 0; y < hd.height(); ++y) {
    across += ((hd.row(y)[x] >> 8) & 255U) > 20 ? 1 : 0;
    CHECK((hd.row(y)[pane.x0 * kHdScale - 1] & 0xff00U) == (hd.colors()[0] & 0xff00U));
    CHECK((hd.row(y)[(pane.x1 + 1) * kHdScale] & 0xff00U) == (hd.colors()[0] & 0xff00U));
  }
  CHECK(across >= 1);
  CHECK(across <= 3);
  // Ends no screen can hold are left out, not drawn wild.
  far.b = {1.0e9F, 5};
  vfx_far_line_draw(screen, pane, 0, 0, 5, 5, 9, far);
}

TEST_CASE("hd: the glow of a line is in the twin only, around the line", "[hd]") {
  Image8 screen(64, 48);
  screen.enable_hd();
  screen.hd_canvas()->set_palette(ramp());
  const Pane pane{4, 4, 59, 43};
  vfx_pane_wipe(screen, Pane{0, 0, 63, 47}, 0);
  const std::vector<std::uint8_t> before(screen.pixels().begin(), screen.pixels().end());
  const HdCanvas& hd = *screen.hd_canvas();
  const auto light = [&](int x, int y) {
    const std::uint32_t c = hd.row(y * kHdScale + 2)[x * kHdScale + 2];
    return ((c >> 16) & 255U) + ((c >> 8) & 255U) + (c & 255U);
  };
  const std::uint32_t dark = light(2, 2);
  // Level, upright, aslant either way, and a single point.
  const std::array<std::array<int, 4>, 5> lines = {
      {{10, 20, 40, 20}, {25, 5, 25, 35}, {10, 8, 40, 32}, {40, 8, 10, 32}, {25, 20, 25, 20}}};
  for (const auto& [x0, y0, x1, y1] : lines) {
    CAPTURE(x0, y0, x1, y1);
    vfx_pane_wipe(screen, Pane{0, 0, 63, 47}, 0);
    vfx_glow_line(screen, pane, x0, y0, x1, y1, 200, 4, 0.8F);
    const int mx = pane.x0 + (x0 + x1) / 2;
    const int my = pane.y0 + (y0 + y1) / 2;
    CHECK(light(mx, my) > dark + 60);
    CHECK(light(pane.x0 + x0, pane.y0 + y0) > dark + 60);
    CHECK(light(pane.x0 + x1, pane.y0 + y1) > dark + 60);
    const int away = x1 < x0 ? -12 : 12;
    CHECK(light(mx + away, my - 12) == dark);
    CHECK(light(2, my) == dark);  // outside the pane
  }
  CHECK(std::ranges::equal(before, screen.pixels()));
}

TEST_CASE("hd show: the cost of a turning sky", "[.hdsky]") {
  Image8 screen(kScreenWidth, kScreenHeight);
  screen.enable_hd();
  screen.hd_canvas()->set_palette(ramp());
  const Pane pane{6, 6, 466, 473};
  for (const bool turning : {false, true}) {
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 100; ++i) {
      const float a = turning ? static_cast<float>(i) * 0.03F : 0;
      vfx_sky(screen, pane, {.rotation = {std::cos(a), 0, std::sin(a), 0, 1, 0, -std::sin(a), 0, std::cos(a)},
                             .focal = 700, .cx = 230, .cy = 233, .seed = 5});
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    std::cout << (turning ? "turning: " : "still: ") << ms / 100 << " ms\n";
  }
}

TEST_CASE("hd: a planet turns with its towns under its clouds", "[hd]") {
  // A place on the near side goes right and comes back from the left.
  HdSpin spin;
  CHECK(hd_spot(spin, 0, 0)[2] > 0.99F);
  spin.ground = 0.125;
  CHECK(hd_spot(spin, 0, 0)[0] > 0.7F);
  spin.ground = 0.5;
  CHECK(hd_spot(spin, 0, 0)[2] < -0.99F);
  CHECK(hd_clouds_at(spin, 0, 0) == 0);

  // No clouds on a husk; on the others some of the sky is clear.
  CHECK(hd_spin_of(3, 0, 0).clouds == 0);
  for (int type = 1; type < 11; ++type) {
    const HdSpin now = hd_spin_of(3, type, 1000);
    const HdSpin later = hd_spin_of(3, type, 2000);
    CHECK(now.ground >= 0);
    CHECK(now.ground < 1);
    CHECK(now.ground != later.ground);
    int clear = 0;
    int thick = 0;
    for (int i = 0; i < 900; ++i) {
      const float c = hd_clouds_at(now, static_cast<float>(i % 30) / 30.0F, static_cast<float>(i / 30) / 15.0F - 0.97F);
      clear += c < 0.05F ? 1 : 0;
      thick += c > 0.25F ? 1 : 0;
    }
    CHECK(clear > 300);
    CHECK(thick > 30);
  }

  // A ball with a dark left and a bright right half: its light is evened out,
  // and it stays within its circle and the clip.
  HdFrame f;
  f.width = 96;
  f.height = 96;
  f.pixels.resize(96U * 96U);
  f.alpha.resize(96U * 96U);
  for (int y = 0; y < 96; ++y) {
    for (int x = 0; x < 96; ++x) {
      const float dx = (static_cast<float>(x) - 47.5F) / 47;
      const float dy = (static_cast<float>(y) - 47.5F) / 47;
      const auto at = static_cast<std::size_t>(y * 96 + x);
      f.alpha[at] = dx * dx + dy * dy < 1 ? 255 : 0;
      f.pixels[at] = 0x07000000U | (static_cast<std::uint32_t>(70 + 45 * dx) * 0x010101U);
    }
  }
  const std::vector<HdGlobe>& globe = hd_globe_of(f);
  REQUIRE(globe.size() > 1);
  CHECK(globe[1].width == globe[0].width / 2);
  const auto value = [&](int x, int y) { return static_cast<int>(globe[0].pixels[static_cast<std::size_t>(y * globe[0].width + x)] & 255U); };
  for (const int y : {globe[0].height / 4, globe[0].height / 2, globe[0].height * 3 / 4}) {
    for (int x = 0; x < globe[0].width; ++x) {
      CHECK(std::abs(value(x, y) - value((x + 1) % globe[0].width, y)) < 12);
      CHECK(std::abs(value(x, y) - 56) < 16);
    }
  }
  HdCanvas hd(64, 48);
  const HdLight light{.cx = 100, .cy = 90, .radius = 50, .to_sun = {0, 0, -1}, .spin = &spin};
  hd_globe_draw(hd, 0, 0, 120, 192, f, light);
  bool right = true;
  for (int y = 0; y < hd.height(); ++y) {
    for (int x = 0; x < hd.width(); ++x) {
      const float far = std::hypot(static_cast<float>(x) + 0.5F - 100, static_cast<float>(y) + 0.5F - 90);
      const bool drawn = (hd.row(y)[x] & 0xffffffU) != 0;
      right = right && (drawn ? far < 51 && x < 120 : far > 49 || x >= 120);
    }
  }
  CHECK(right);
}

TEST_CASE("hd: a trail and a text's shade are in the twin only, within the pane", "[hd]") {
  Image8 plain(64, 48);
  Image8 screen(64, 48);
  screen.enable_hd();
  screen.hd_canvas()->set_palette(ramp());
  const Pane pane{4, 4, 59, 43};
  vfx_pane_wipe(screen, Pane{0, 0, 63, 47}, 0);
  HdCanvas& hd = *screen.hd_canvas();
  const auto sum = [&](bool inside) {
    std::uint64_t n = 0;
    for (int y = 0; y < hd.height(); ++y) {
      for (int x = 0; x < hd.width(); ++x) {
        const bool in = x >= pane.x0 * kHdScale && y >= pane.y0 * kHdScale && x < (pane.x1 + 1) * kHdScale && y < (pane.y1 + 1) * kHdScale;
        n += in == inside ? ((hd.row(y)[x] >> 8) & 255U) : 0;
      }
    }
    return n;
  };
  const std::uint64_t dark = sum(true);
  const std::uint64_t around = sum(false);
  vfx_trail(screen, pane, {.x = 5, .y = 5, .half = 2}, {.x = 50, .y = 30, .half = 6}, 9);
  CHECK(sum(true) == dark);  // burnt out
  vfx_trail(screen, pane, {.x = -20, .y = -10, .half = 2, .power = 0.1F}, {.x = 50, .y = 30, .half = 6, .power = 1}, 9);
  const std::uint64_t lit = sum(true);
  CHECK(lit > dark + 1000);
  const auto green = [&](int x, int y) { return (hd.row((pane.y0 + y) * kHdScale + 2)[(pane.x0 + x) * kHdScale + 2] >> 8) & 255U; };
  CHECK(green(50, 30) > green(5, 4));
  CHECK(green(10, 35) == green(5, 38));
  vfx_dim(screen, pane, 45, 28, 80, 33, 3, 0.5F);
  CHECK(sum(true) < lit);
  CHECK(sum(false) == around);
  CHECK(std::ranges::equal(plain.pixels(), screen.pixels()));
}

TEST_CASE("hd: films with a picture outside the screen are refused", "[hd]") {
  const test::TempDir dir("oa_film");
  const auto film = [&](const char* name, std::array<std::uint32_t, 4> box) {
    std::string d = "OAHM";
    put_u32(d, 1);
    for (const std::uint32_t v : box) {
      put_u32(d, v);
    }
    put_u32(d, 36);
    put_u32(d, 0);
    put_u32(d, 0);
    write_file(dir.path / "film" / name, d);
  };
  film("good.hdm", {112, 115, 416, 250});
  film("wide.hdm", {600, 0, 41, 10});
  film("huge.hdm", {0xfffffff0U, 0, 32, 10});
  film("none.hdm", {0, 0, 0, 10});
  set_hd_store(std::make_unique<HdStore>(dir.path));
  const std::unique_ptr<HdFilm> good = HdFilm::open("good.flc");
  CHECK(good != nullptr);
  CHECK(HdFilm::open("wide.flc") == nullptr);
  CHECK(HdFilm::open("huge.flc") == nullptr);
  CHECK(HdFilm::open("none.flc") == nullptr);
  CHECK(HdFilm::open("missing.flc") == nullptr);
  // A frame that cannot be read changes nothing.
  HdCanvas hd(640, 480);
  hd.take_dirty();
  good->draw(hd, 0);
  good->draw(hd, 1);
  CHECK(hd.take_dirty().empty());
  // The subtitles' colours start within the palette.
  hd.set_film(true);
  hd.set_film_target(VgaPalette{}, 5000);
  CHECK(hd.shown_dac(VgaPalette{}).dac[0] == 0);
  set_hd_store(nullptr);
}

TEST_CASE("hd: names of the pack's files", "[hd]") {
  CHECK(HdStore::key("DATA\\RaceFlag.SHP") == "raceflag_shp");
  CHECK(HdStore::key("0OPENING.GIF") == "0opening_gif");
}

TEST_CASE("hd: the option and the command line", "[hd]") {
  RemakeOptions options;
  options.scaling = Scaling::kHd;
  CHECK(parse_options(format_options(options)) == options);
  options.stretch = true;
  CHECK(parse_options(format_options(options)) == options);
  // A file without the line keeps 4:3.
  CHECK_FALSE(parse_options("fullscreen=1\nscaling=hd\n").stretch);
  const std::vector<std::string_view> args = {"--hd", "pack", "--strings", "uk.txt", "--save-dir", "saves"};
  const CommandLine o = parse_command_line(args);
  CHECK(o.hd == "pack");
  CHECK(o.strings == "uk.txt");
  CHECK(o.save_dir == "saves");
  CHECK_FALSE(o.scaling.has_value());
}

TEST_CASE("hd: translations of the engine's texts", "[hd]") {
  CHECK(to_cp1251("Ok 1") == "Ok 1");
  CHECK(to_cp1251("Їжак, ґанок, Єдність") ==
        "\xaf\xe6\xe0\xea, \xb4\xe0\xed\xee\xea, \xaa\xe4\xed\xb3\xf1\xf2\xfc");
  CHECK(tr("Nothing of the kind") == "Nothing of the kind");
  const test::TempDir dir("oa_tr");
  write_file(dir.path / "uk.txt", "# comment\r\nTest text=Так\r\n[help]\r\nhelp oa_x\r\n");
  load_translations(dir.path / "uk.txt");
  CHECK(tr("Test text") == "\xd2\xe0\xea");
  CHECK(translated_help() == "help oa_x\n");
  // Back to the English texts for the other tests.
  write_file(dir.path / "none.txt", "[help]\n");
  load_translations(dir.path / "none.txt");
  CHECK(translated_help().empty());
}

}  // namespace
}  // namespace oa
