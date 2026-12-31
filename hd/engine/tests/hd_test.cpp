// The HD twin of the screen, the art pack and the translations of the
// engine's own texts. No game files needed.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "app/command_line.h"
#include "assets/hd_store.h"
#include "core/hd_canvas.h"
#include "core/image.h"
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
