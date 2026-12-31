// Every long text of the game against the box it is drawn in: the help
// windows with the tutorials, and the species histories. Meant for a
// translation, whose texts are longer than the originals; the originals pass
// too.

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cctype>
#include <format>
#include <string>
#include <string_view>
#include <vector>

#include "assets/help_txt.h"
#include "assets/static_strings.h"
#include "core/image.h"
#include "game/negotiation.h"
#include "game_data.h"
#include "gfx/font.h"
#include "screens/start_game_wnd.h"
#include "ui_rig.h"

namespace oa {
namespace {

// The text area of the help window (ui/help_wnd.cpp).
constexpr Pane kHelpText{10, 10, 0x145, 0xcf};

// The names of the topics of a help file, `end` left out.
std::vector<std::string> topics(std::string_view data) {
  std::vector<std::string> out;
  std::size_t at = 0;
  while (at < data.size()) {
    std::size_t end = data.find('\n', at);
    end = end == std::string_view::npos ? data.size() : end;
    std::string line(data.substr(at, end - at));
    at = end + 1;
    std::ranges::transform(line, line.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (!line.starts_with("help ")) {
      continue;
    }
    line = line.substr(line.find_first_not_of(' ', 5));
    line = line.substr(0, line.find_first_of(" \t\r"));
    if (line != "end") {
      out.push_back(line);
    }
  }
  return out;
}

// `text` with names in place of its printf arguments.
std::string filled(std::string text) {
  for (const auto& [from, to] : {std::pair<std::string_view, std::string_view>{"%s", "Abcdefghijk Lmnopqrst"},
                                 {"%d", "100"},
                                 {"%.0s", ""}}) {
    for (std::size_t at = text.find(from); at != std::string::npos; at = text.find(from, at + to.size())) {
      text.replace(at, from.size(), to);
    }
  }
  return text;
}

TEST_CASE("every help text fits its window", "[ui][content][text]") {
  OA_REQUIRE_GAME_FILES(files);
  test::UiRig rig(files);
  Image8 page(640, 480);
  for (const std::string_view file :
       {"help.txt", "gizhelp.txt", "planhelp.txt", "tutintro.txt", "beginnew.txt", "galactic.txt", "battle.txt",
        "planet.txt", "ship.txt", "species.txt"}) {
    const std::vector<std::uint8_t> data = files.load(file);
    for (const std::string& name :
         topics(std::string_view(reinterpret_cast<const char*>(data.data()), data.size()))) {
      const HelpTopic topic = parse_help_topic(data, name, file, 167, 102);
      int bottom = 0;  // of the text above, on this page
      for (int i = 0; i < topic.element_count; ++i) {
        const HelpElement& e = topic.elements[static_cast<std::size_t>(i)];
        if (e.kind == HelpElement::Kind::kText && (e.flags & (kFontCenterV | kFontAboveV | kFontBottom)) == 0) {
          GameFont& font = e.small_font ? rig.wm.small_font() : rig.wm.large_font();
          font.pane() = kHelpText;
          const int width = (e.flags & kFontCenterH) != 0 ? 0 : (kHelpText.x1 - kHelpText.x0) - e.x;
          const int height = font.draw_wrapped(page, e.x, e.y, filled(e.text), e.flags, e.color, 0xff, width);
          INFO(std::format("{} {} element {}: {} high at {}, the text above ends at {}", file, name, i, height, e.y,
                           bottom));
          CHECK(e.y + height <= kHelpText.y1 - kHelpText.y0 + 1);
          // The colony's name of these two is beside the text, over the picture.
          CHECK((e.y >= bottom || name == "colonize" || name == "maxcolonize"));
          bottom = e.y + height;
        }
        bottom = e.page_end ? 0 : bottom;
      }
    }
  }
}

TEST_CASE("every species history fits its boxes", "[ui][content][text]") {
  OA_REQUIRE_GAME_FILES(files);
  test::UiRig rig(files);
  Image8 page(640, 480);
  GameFont& font = rig.wm.large_font();
  const std::vector<std::uint8_t> data = files.load("history.txt");
  for (int species = 0; species < 21; ++species) {
    for (int atmosphere = 0; atmosphere < 3; ++atmosphere) {
      const SpeciesHistory h = parse_species_history(data, species, atmosphere, rig.wm.static_string(101 + species));
      INFO(std::format("species {} atmosphere {}", species, atmosphere));
      // The boxes and widths of StartGameWnd::draw.
      font.pane() = Pane{7, 0x105, 0x278, 0x1d1};
      CHECK(10 + font.draw_wrapped(page, 10, 10, h.text, 0, kDefault, 0xff, 599) <= 0x1d1 - 0x105 + 1);
      font.pane() = Pane{0x138, 0x2e, 0x278, 0xf5};
      CHECK(10 + font.draw_wrapped(page, 10, 10, h.intro, 0, kDefault, 0xff, 0x126) <= 0xf5 - 0x2e + 1);
      CHECK(font.string_width(h.title) <= 0x25a);
    }
  }
}

// Diplomacy: the alien's sentence in its box and the player's options, two
// lines a row, with the longest names in place of the variables.
TEST_CASE("every diplomacy line fits its box", "[ui][content][text]") {
  OA_REQUIRE_GAME_FILES(files);
  test::UiRig rig(files);
  Image8 page(640, 480);
  GameFont& font = rig.wm.large_font();
  std::string longest;
  for (int s = 0; s < 21; ++s) {
    const std::string name = rig.wm.static_string(101 + s);
    longest = font.string_width(name) > font.string_width(longest) ? name : longest;
  }
  const auto height = [&](std::string text, const Pane& pane, int x, int y, int width) {
    for (std::size_t at = text.find('%'); at != std::string::npos; at = text.find('%', at + 1)) {
      text.replace(at, 2, text[at + 1] == 's' ? "Rigel Kent" : longest);
    }
    text.erase(text.find_last_not_of("\r\n ") + 1);
    font.pane() = pane;
    return y + font.draw_wrapped(page, x, y, text, 0, kDefault, 0xff, width);
  };
  int tall = 0;  // the options of three lines
  const auto check = [&](const std::string& file, bool player) {
    const game::DipSentences d = game::parse_dip_sentences(files.load(file));
    // The boxes of PLAYERDIP's rows (without the scroll bar) and ALIENDIP.
    const Pane pane = player ? Pane{337, 326, 617, 354} : Pane{336, 215, 632, 316};
    const auto one = [&](const std::string& text) {
      INFO(file << ": " << text);
      if (player) {
        tall += height(text, pane, 8, 3, pane.x1 - pane.x0 - 0x10) > pane.y1 - pane.y0 + 1 ? 1 : 0;
      } else {
        CHECK(height(text, pane, 0, 0, pane.x1 - pane.x0 - 5) <= pane.y1 - pane.y0 + 1);
      }
    };
    std::ranges::for_each(d.actions, one);
    std::ranges::for_each(d.responses, one);
  };
  check("PLAYER.DIP", true);
  CHECK(tall <= 3);  // with these names the originals have three
  for (int s = 0; s < 21; ++s) {
    check(std::format("RACE{:02}.DIP", s), false);
  }
}

}  // namespace
}  // namespace oa
