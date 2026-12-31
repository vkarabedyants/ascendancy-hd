// The HD pack with the game's files. A show of the battle effects on the HD twin, for looking at and timing:
// every gizmo fired on the System Display of the install's RESUME.GAM. Run
// by hand (`[.hdshow]`) with OA_DATA, OA_HD (the pack) and OA_SHOTS (the
// folder of the pictures) set.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <format>
#include <iostream>
#include <string>
#include <vector>

#include "assets/hd_store.h"
#include "core/hd_canvas.h"
#include "core_session.h"
#include "game/session.h"
#include "game/ship.h"
#include "game_data.h"
#include "platform/screenshot.h"
#include "screens/bat_control_wnd.h"
#include "screens/bat_mode_wnd.h"
#include "ui/list_box.h"
#include "ui_rig.h"

namespace oa {
namespace {

constexpr int kScreenStarSystem = 16;

struct Show {
  explicit Show(const GameFiles& files) : session(files, files.load("RESUME.GAM")), rig(files, &session) {
    rig.wm.restore_window_state();
    game::Cosmos& c = cosmos();
    const int player = session.session().player_race;
    // The player's biggest ship in a system, and a big one of another race,
    // brought there.
    for (std::size_t i = 0; i < c.ships.size(); ++i) {
      const game::Ship& s = c.ships[i];
      if (s.owner == player && s.location_kind == game::ShipLocation::kSystem &&
          (mine == game::kNone || s.hull_size > c.ships[static_cast<std::size_t>(mine)].hull_size)) {
        mine = static_cast<game::ShipIndex>(i);
      } else if (s.owner >= 0 && s.owner != player && s.location_kind != game::ShipLocation::kNone &&
                 (other == game::kNone || s.hull_size > c.ships[static_cast<std::size_t>(other)].hull_size)) {
        other = static_cast<game::ShipIndex>(i);
      }
    }
    REQUIRE(mine != game::kNone);
    REQUIRE(other != game::kNone);
    game::Ship& a = c.ships[static_cast<std::size_t>(mine)];
    game::Ship& b = c.ships[static_cast<std::size_t>(other)];
    b.location_kind = game::ShipLocation::kSystem;
    b.location = a.location;
    a.position = {-1300.0F, -900.0F, 300.0F};
    b.position = {900.0F, -900.0F, 300.0F};
    c.selected_star = a.location;
    const auto p = static_cast<std::size_t>(player);
    const auto o = static_cast<std::size_t>(b.owner);
    c.races[p].relation[o] = game::kWar;
    c.races[o].relation[p] = game::kWar;
    rig.move(600, 20);
    rig.wm.set_screen(kScreenStarSystem, true);
    rig.pass();
  }

  game::Cosmos& cosmos() { return session.session().game->cosmos; }
  BatModeWnd& view() { return *dynamic_cast<BatModeWnd*>(rig.wm.find_window("BatModeWnd")); }
  BatControlWnd& control() { return *dynamic_cast<BatControlWnd*>(rig.wm.find_window("BatControlWnd")); }

  // Starts the effect of gizmo `g`; false when it cannot be used here.
  bool start(std::size_t g) {
    game::Session& s = session.session();
    game::Ship& user = cosmos().ships[static_cast<std::size_t>(mine)];
    user.slots[0] = {static_cast<std::int8_t>(g), 1, 0};
    user.power = 1000;
    control().select(BatControlWnd::kObjectShip, mine);
    const game::Gizmo& gizmo = s.tables->gizmos.at(g);
    const int category = (gizmo.flags & 0x80) != 0 ? 4 : gizmo.category;
    control().handle_event(category == 0   ? BatControlWnd::kMessageWeapons
                           : category == 1 ? BatControlWnd::kMessageShields
                           : category == 4 ? BatControlWnd::kMessagePassive
                                           : BatControlWnd::kMessageSpecials,
                           0, 0);
    auto& list = *dynamic_cast<ListBox*>(rig.wm.find_window("BatListWnd"));
    int row = -1;
    for (int i = 0; i < list.count(); ++i) {
      row = list.item(i).object == 0 ? i : row;
    }
    if (row < 0) {
      return false;
    }
    control().handle_event(kEventListPick, row, kEventLeftClick);
    if (view().state() == BatModeWnd::State::kTargeting) {
      control().check_target(BatControlWnd::kObjectShip, other);
      view().set_state(BatModeWnd::State::kIdle);
      control().execute(BatControlWnd::kObjectShip, other);
    }
    return view().state() == BatModeWnd::State::kAnimating;
  }

  void shot(const std::filesystem::path& folder, const std::string& name) {
    save_bmp(folder / (name + ".my.bmp"), rig.wm.screen(), Palette::from_vga(rig.gs.shadow()));
    if (HdCanvas* hd = rig.gs.screen().hd_canvas()) {
      std::vector<std::uint32_t> px(static_cast<std::size_t>(hd->width()) * static_cast<std::size_t>(hd->height()));
      hd_through_dac(*hd, rig.gs.shadow(), 0, hd->height(), px.data());
      save_bmp24(folder / (name + ".my.bmp.hd.bmp"), px, hd->width(), hd->height());
    }
  }

  test::CoreGameSession session;
  game::ShipIndex mine = game::kNone;
  game::ShipIndex other = game::kNone;
  test::UiRig rig;
};

// The flags' twin is the race's colour over a picture without it: a colour
// table must not move that picture where the original's pixel is the race's
// but the smooth outline has left it.
TEST_CASE("hd: no race colour lies beside the race's part of a flag", "[hd]") {
  OA_REQUIRE_GAME_FILES(files);
  test::UiRig rig(files);
  const ShapeTable& flags = rig.wm.shapes().get("DATA\\raceflag.shp");
  const HdColors colors = [] {
    HdColors c{};
    for (std::size_t i = 0; i < c.size(); ++i) {
      c[i] = static_cast<std::uint32_t>((i << 24) | (i * 0x010101U));
    }
    return c;
  }();
  std::size_t edges = 0;
  for (std::size_t n = 0; n < flags.size(); ++n) {
    if (!flags.at(n).hd) {
      SKIP("OA_HD is not set to an HD pack");
    }
    const std::shared_ptr<HdFrame> f = flags.at(n).hd->frame(flags.at(n), colors);
    for (std::size_t i = 0; i < f->matte.size(); ++i) {
      if (f->matte[i] != 255) {
        ++edges;
        const std::uint32_t index = f->base[i] >> 24;
        REQUIRE((index < 0x10 || index > 0x13));
      }
    }
  }
  CHECK(edges > 0);
}

TEST_CASE("hd show: ships blown up", "[.hdblast]") {
  OA_REQUIRE_GAME_FILES(files);
  const char* folder = std::getenv("OA_SHOTS");
  REQUIRE(folder != nullptr);
  for (const std::size_t g : {std::size_t{0}, std::size_t{1}, std::size_t{3}}) {
    Show r(files);
    game::Ship& target = r.cosmos().ships[static_cast<std::size_t>(r.other)];
    // Within the weapon's reach, before the camera.
    r.cosmos().ships[static_cast<std::size_t>(r.mine)].position = {-350.0F, 1100.0F, 200.0F};
    target.position = {150.0F, 1100.0F, 200.0F};
    if (g < 3) {
      target.hit_points = 1;
      target.shield = 0;
    }
    REQUIRE(r.start(g));
    CHECK((r.cosmos().ships[static_cast<std::size_t>(r.mine)].action_result & 1) != 0);
    int ticks = 0;
    double worst = 0;
    double total = 0;
    for (bool seen = false; ticks < 400; ++ticks) {
      const auto t0 = std::chrono::steady_clock::now();
      r.view().effect_tick();
      const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
      worst = std::max(worst, ticks < 2 ? 0 : ms);
      total += ms;
      if (r.view().effect() == 0xff && seen) {
        break;
      }
      seen = r.view().effect() != 0xff;
      if (ticks % 4 == 1) {
        r.shot(folder, std::format("boom{}_{:03}", g, ticks));
      }
    }
    std::cout << std::format("gizmo {}: {} ticks, {:.1f} ms a tick, worst {:.1f}\n", g, ticks, total / (ticks + 1), worst);
  }
}

TEST_CASE("hd show: every gizmo's effect", "[.hdshow]") {
  OA_REQUIRE_GAME_FILES(files);
  const char* folder = std::getenv("OA_SHOTS");
  REQUIRE(folder != nullptr);
  std::size_t count = 0;
  {
    Show first(files);
    first.shot(folder, "system");
    count = first.session.session().tables->gizmos.size();
  }
  int shown = 0;
  for (std::size_t g = 0; g < count; ++g) {
    Show r(files);
    bool started = false;
    try {
      started = r.start(g);
    } catch (const std::exception& e) {
      std::cout << std::format("gizmo {}: {}\n", g, e.what());
    }
    if (!started) {
      continue;
    }
    ++shown;
    double worst = 0;
    double total = 0;
    int ticks = 0;
    bool seen = false;
    for (; ticks < 400; ++ticks) {
      const auto t0 = std::chrono::steady_clock::now();
      try {
        r.view().effect_tick();
      } catch (const std::exception& e) {
        // A gizmo with another kind of target (a lane).
        std::cout << std::format("gizmo {}: {}\n", g, e.what());
        break;
      }
      const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
      worst = std::max(worst, ticks < 2 ? 0 : ms);
      total += ms;
      if (r.view().effect() != 0xff) {
        seen = true;
        if (ticks == 6 || ticks == 16 || ticks == 30) {
          r.shot(folder, std::format("fx{:02}_{:02}", g, ticks));
        }
      } else if (seen) {
        break;
      }
    }
    std::cout << std::format("gizmo {:2} {:28} {:3} ticks, {:5.1f} ms a tick, worst {:5.1f}\n", g,
                             r.session.session().tables->gizmos[g].name.substr(0, 28), ticks, total / (ticks + 1),
                             worst);
  }
  std::cout << shown << " effects of " << count << " gizmos\n";
  CHECK(shown > 10);
}

}  // namespace
}  // namespace oa
