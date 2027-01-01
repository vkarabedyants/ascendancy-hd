// The research screen's hints (`screens/res_hints.h`) with the project's
// translation `hd/lang/uk.txt`, found beside the pack of OA_HD: every
// technology has one, its words and numbers are whole, its box fits.

#include <catch2/catch_test_macros.hpp>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

#include "core_session.h"
#include "game/session.h"
#include "game/tables.h"
#include "game_data.h"
#include "screens/res_hints.h"
#include "screens/res_wnd.h"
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

}  // namespace
}  // namespace oa
