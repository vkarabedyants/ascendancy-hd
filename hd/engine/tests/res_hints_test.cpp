// The research screen's hints (`screens/res_hints.h`) with the project's
// translation `hd/lang/uk.txt`, found beside the pack of OA_HD: every
// technology has one, its words and numbers are whole, its box fits.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <span>
#include <string>
#include <vector>

#include "core_session.h"
#include "game/session.h"
#include "game/ship.h"
#include "game/ship_design.h"
#include "game/tables.h"
#include "game_data.h"
#include "screens/res_hints.h"
#include "screens/res_wnd.h"
#include "screens/ship_des_wnd.h"
#include "ui/list_box.h"
#include "ui/tr.h"
#include "ui_rig.h"

namespace oa {
namespace {

constexpr int kScreenResearch = 20;
constexpr Pane kTree{7, 46, 476, 472};
// More passes than the dwell and the linger of the hints.
constexpr int kLongPause = 200;

// The translation for the time of a test.
struct Strings {
  explicit Strings(const std::filesystem::path& file) { load_translations(file); }
  Strings(const Strings&) = delete;
  Strings& operator=(const Strings&) = delete;
  ~Strings() {
    const std::filesystem::path none = std::filesystem::temp_directory_path() / "oa_no_strings.txt";
    std::ofstream(none).close();
    load_translations(none);
    std::filesystem::remove(none);
  }
};

std::filesystem::path strings_file() {
  const char* hd = std::getenv("OA_HD");
  return hd == nullptr ? std::filesystem::path() : std::filesystem::path(hd).parent_path() / "lang" / "uk.txt";
}

// The shipped day-820 game on the research screen, every technology known.
struct Rig {
  explicit Rig(const GameFiles& files) : session(files, files.load("RESUME.GAM")), rig(files, &session) {
    rig.wm.restore_window_state();
    for (std::size_t i = 0; i < session.session().game->research.count; ++i) {
      session.session().game->research.items[i].known_mask |= 1;
    }
    rig.move(600, 460);
    rig.wm.set_screen(kScreenResearch, true);
    wait(3);
  }
  void wait(int passes) {
    for (int i = 0; i < passes; ++i) {
      rig.pass();
    }
  }
  ResWnd& window() { return *dynamic_cast<ResWnd*>(rig.wm.find_window("RESWIN")); }

  test::CoreGameSession session;
  test::UiRig rig;
};

TEST_CASE("research hints: none without a translation", "[hints][content]") {
  OA_REQUIRE_GAME_FILES(files);
  CHECK_FALSE(research_hints());
  Rig r(files);
  ResWnd& w = r.window();
  w.camera().position[1] = w.positions()[0][1];
  w.draw(kDrawNormal);
  const ScreenPoint p = w.screen_position(0);
  r.rig.move(kTree.x0 + p.x, kTree.y0 + p.y);
  r.wait(kLongPause);
  CHECK(w.hovered() != ResWnd::kNone);
  CHECK(w.hinted_item() == ResWnd::kNone);
}

TEST_CASE("research hints: every technology tells what it gives", "[hints][content]") {
  OA_REQUIRE_GAME_FILES(files);
  const std::filesystem::path file = strings_file();
  if (!std::filesystem::exists(file)) {
    SKIP("OA_HD is not set to the project's pack");
  }
  const Strings strings(file);
  REQUIRE(research_hints());
  Rig r(files);
  const game::Session& s = r.session.session();
  const game::GameTables& tables = *s.tables;
  std::ofstream dump;
  if (const char* shots = std::getenv("OA_SHOTS"); shots != nullptr && *shots != '\0') {
    dump.open(std::filesystem::path(shots) / "hints.txt", std::ios::binary);
  }
  const auto whole = [](const std::string& text) { return text.find('%') == std::string::npos || text.find("50%") != std::string::npos; };
  for (std::uint16_t i = 0; i < s.game->research.count; ++i) {
    CAPTURE(i);
    const std::vector<Fruit> fruits = research_fruits(tables, i, "small", "large", "gigantic");
    const std::string next = research_next(s.game->research, i);
    CHECK_FALSE(fruits.empty());
    dump << "== " << i << ' ' << game::name_view(s.game->research.items[i].name) << '\n';
    for (const Fruit& f : fruits) {
      const std::string effect = fruit_effect(tables, f);
      const std::string price = fruit_price(tables, f);
      CAPTURE(f.name, effect, price);
      CHECK_FALSE(effect.empty());
      CHECK(whole(effect));
      CHECK(price.find('%') == std::string::npos);
      CHECK(effect.find('?') == std::string::npos);
      dump << f.name << ": " << effect << " [" << price << "]\n";
    }
    dump << next << '\n';
  }
}

TEST_CASE("research hints: the box beside the technology, the column kept for its fruits", "[hints][content]") {
  OA_REQUIRE_GAME_FILES(files);
  const std::filesystem::path file = strings_file();
  if (!std::filesystem::exists(file)) {
    SKIP("OA_HD is not set to the project's pack");
  }
  const Strings strings(file);
  Rig r(files);
  ResWnd& w = r.window();
  const std::size_t count = r.session.session().game->research.count;
  const auto inside = [](const Pane& p, int x, int y) { return p.x0 <= x && x <= p.x1 && p.y0 <= y && y <= p.y1; };
  std::size_t seen = 0;
  for (std::size_t i = 0; i < count; ++i) {
    CAPTURE(i);
    w.camera().position[1] = w.positions()[i][1];
    r.rig.move(600, 460);
    w.draw(kDrawNormal);
    const ScreenPoint p = w.screen_position(i);
    const int x = kTree.x0 + p.x;
    const int y = kTree.y0 + p.y;
    r.rig.move(x, y);
    r.wait(kLongPause);
    if (w.hovered() != i) {
      continue;  // behind another one
    }
    ++seen;
    CHECK(w.focus() == i);
    CHECK(w.hinted_item() == i);
    const Pane& box = w.hint_box();
    CHECK(box.x0 > kTree.x0);
    CHECK(box.y0 > kTree.y0);
    CHECK(box.x1 < kTree.x1);
    CHECK(box.y1 < kTree.y1);
    CHECK_FALSE(inside(box, x, y));
    // To each of its fruits.
    for (std::size_t k = 0; k < w.fruit_places().size(); ++k) {
      const Pane at = w.fruit_places()[k].pane;
      r.rig.move((at.x0 + at.x1) / 2, (at.y0 + at.y1) / 2);
      r.wait(kLongPause);
      CHECK(w.focus() == i);
      CHECK(w.hinted_item() == ResWnd::kNone);
      REQUIRE(w.hinted_fruit().has_value());
      CHECK(*w.hinted_fruit() == w.fruit_places()[k].fruit);
      CHECK(w.hint_box().x1 < kTree.x1);
      CHECK(w.hint_box().y0 > kTree.y0);
      CHECK(w.hint_box().y1 < kTree.y1);
    }
  }
  CHECK(seen > count / 2);
  // Away from both, the column goes back to the project.
  r.rig.move(600, 460);
  r.wait(kLongPause);
  CHECK(w.focus() == ResWnd::kNone);
  CHECK_FALSE(w.hinted_fruit().has_value());
}

// The same game on the ship design screen, refitting one of the player's ships
// with the largest hull, every component known.
struct DesignRig {
  explicit DesignRig(const GameFiles& files) : session(files, files.load("RESUME.GAM")), rig(files, &session) {
    rig.wm.restore_window_state();
    game::Session& s = session.session();
    for (std::size_t i = 0; i < s.game->research.count; ++i) {
      s.game->research.items[i].known_mask |= 1;
    }
    for (game::Ship& one : s.game->cosmos.ships) {
      if (one.owner == s.player_race && one.gizmo_count > 0) {
        ship = &one;
        break;
      }
    }
    REQUIRE(ship != nullptr);
    ship->hull_size = 3;
    window().open(ship, ShipDesWnd::kRefit, false);
    away();
    rig.wm.set_screen(kScreenShipDesign, true);
    wait(3);
  }
  void wait(int passes) {
    for (int i = 0; i < passes; ++i) {
      rig.pass();
    }
  }
  // Onto the strength bars, which have no hint.
  void away() { rig.move(150, 50); }
  ShipDesWnd& window() { return *dynamic_cast<ShipDesWnd*>(rig.wm.find_window("SHIPDESSCREEN")); }
  ListBox& list() { return *dynamic_cast<ListBox*>(rig.wm.find_window("GIZLIST")); }
  std::vector<std::uint8_t> picture() {
    const auto p = rig.wm.screen().pixels();
    return {p.begin(), p.end()};
  }
  static constexpr int kScreenShipDesign = 8;

  test::CoreGameSession session;
  test::UiRig rig;
  game::Ship* ship = nullptr;
};

// Where two pictures of the screen differ: the box around it, empty for the
// same.
std::string changed(const std::vector<std::uint8_t>& a, const std::vector<std::uint8_t>& b) {
  Pane box{640, 480, -1, -1};
  for (std::size_t i = 0; i < a.size(); ++i) {
    if (a[i] != b[i]) {
      const int x = static_cast<int>(i % 640);
      const int y = static_cast<int>(i / 640);
      box = {std::min(box.x0, x), std::min(box.y0, y), std::max(box.x1, x), std::max(box.y1, y)};
    }
  }
  return box.x1 < 0 ? std::string() : std::format("{},{}..{},{}", box.x0, box.y0, box.x1, box.y1);
}

TEST_CASE("ship design hints: none without a translation", "[hints][content]") {
  OA_REQUIRE_GAME_FILES(files);
  DesignRig r(files);
  r.rig.move(550, 150);
  r.wait(kLongPause);
  CHECK_FALSE(r.window().hint().has_value());
}

TEST_CASE("ship design hints: every component tells what it is, and leaves no trace", "[hints][content]") {
  OA_REQUIRE_GAME_FILES(files);
  const std::filesystem::path file = strings_file();
  if (!std::filesystem::exists(file)) {
    SKIP("OA_HD is not set to the project's pack");
  }
  const Strings strings(file);
  DesignRig r(files);
  ShipDesWnd& w = r.window();
  const auto within = [](const Pane& box, const Pane& room) {
    return box.x0 > room.x0 && box.y0 > room.y0 && box.x1 < room.x1 && box.y1 < room.y1;
  };
  constexpr Pane kDock{7, 0x72, 0x141, 0x150};
  constexpr Pane kGrid{0x14a, 0x72, 0x1dc, 0x1d8};
  // The list of each category, every row of it.
  std::size_t listed = 0;
  for (const int message : {ShipDesWnd::kMessageWeapons, ShipDesWnd::kMessageDefenses, ShipDesWnd::kMessageEngines,
                            ShipDesWnd::kMessageSensors, ShipDesWnd::kMessageEnergy, ShipDesWnd::kMessageSpecial}) {
    r.away();
    w.handle_event(message, 0, 0);
    r.wait(3);
    ListBox& list = r.list();
    for (int row = 0; row < list.count(); ++row) {
      CAPTURE(message, row);
      r.away();
      list.scroll_to(row);
      list.draw(kDrawNormal);
      r.wait(3);
      const std::vector<std::uint8_t> before = r.picture();
      int y = 90;
      while (y < 470 && list.row_at(550, y) != row) {
        ++y;
      }
      REQUIRE(y < 470);
      r.rig.move(550, y + 8);
      r.wait(kLongPause);
      REQUIRE(w.hint().has_value());
      CHECK(w.hint()->place == ShipDesWnd::Hint::Place::kList);
      CHECK(w.hint()->gizmo == list.item(row).data);
      CAPTURE(w.hint_box().x0, w.hint_box().y0, w.hint_box().x1, w.hint_box().y1, r.session.session().tables->gizmos[static_cast<std::size_t>(list.item(row).data)].name);
      CHECK(within(w.hint_box(), kGrid));
      r.away();
      r.wait(kLongPause);
      CHECK_FALSE(w.hint().has_value());
      CHECK(changed(before, r.picture()).empty());
      ++listed;
    }
  }
  CHECK(listed > 60);
  // In a slot, and the selected one.
  const std::span<const game::DesignCell> cells = game::ship_design_cells(r.ship->hull_size);
  for (std::size_t i = 0; i < game::kGizmoCount; ++i) {
    const std::size_t slot = i % cells.size();
    CAPTURE(i, slot);
    r.ship->slots[slot].gizmo = static_cast<std::int8_t>(i);
    w.draw(kDrawNormal);
    r.wait(3);
    const std::vector<std::uint8_t> before = r.picture();
    const game::DesignPoint p = game::design_cell_point(cells[slot]);
    REQUIRE(game::ship_design_slot_at(p.x, p.y, r.ship->hull_size) == static_cast<int>(slot));
    r.rig.move(p.x, p.y);
    r.wait(kLongPause);
    REQUIRE(w.hint().has_value());
    CHECK(w.hint()->place == ShipDesWnd::Hint::Place::kSlot);
    CHECK(w.hint()->gizmo == static_cast<int>(i));
    CHECK(within(w.hint_box(), kDock));
    r.away();
    r.wait(kLongPause);
    CHECK(changed(before, r.picture()).empty());
  }
  r.rig.move(400, 60);
  r.wait(kLongPause);
  REQUIRE(w.hint().has_value());
  CHECK(w.hint()->place == ShipDesWnd::Hint::Place::kSelected);
  CHECK(w.hint()->gizmo == w.selected_gizmo());
  CHECK(within(w.hint_box(), kDock));
}

}  // namespace
}  // namespace oa
