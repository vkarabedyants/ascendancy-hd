// The hints of the research and the ship design screens: in a few words, what
// a technology and the buildings, devices and hulls it allows give. The words are those of the
// translation file (`ui/tr.h`, its `@` lines; without them there are no
// hints, and the screen is the original's), the numbers those of the game's
// tables, so that a hint cannot disagree with the rules.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "core/image.h"
#include "game/tables.h"
#include "gfx/vfx.h"

namespace oa::game {
struct Research;
}  // namespace oa::game

namespace oa {

class GameFont;

// Something a technology allows.
struct Fruit {
  enum class Kind : std::uint8_t { kItem, kGizmo, kHull };
  Kind kind = Kind::kItem;
  std::size_t index = 0;
  std::string name;

  bool operator==(const Fruit&) const = default;
};

// Whether the translation has the hints' words.
bool research_hints();

// What the technology `item` allows, in the order of the info column; the
// names of its ship hulls are `small_hulls` (the ships of `planitem.txt`),
// `large_hull` and `gigantic_hull`.
std::vector<Fruit> research_fruits(const game::GameTables& tables, std::uint16_t item, const std::string& small_hulls,
                                   const std::string& large_hull, const std::string& gigantic_hull);

// The effect of `fruit` ("Industry +3").
std::string fruit_effect(const game::GameTables& tables, const Fruit& fruit);
// Its price and limits ("Cost 110, uses 1 population").
std::string fruit_price(const game::GameTables& tables, const Fruit& fruit);

// The technologies `item` is needed for ("Leads to: ..."), empty for none.
std::string research_next(const game::Research& research, std::uint16_t item);

// A hint's colours, before a part of its text.
inline constexpr std::string_view kHintName = "|027|";   // yellow
inline constexpr std::string_view kHintText = "|243|";   // white
inline constexpr std::string_view kHintMinor = "|110|";  // pale blue

// The hint's paragraph about `fruit`: its name, effect and, with `price`,
// its price.
std::string fruit_hint(const game::GameTables& tables, const Fruit& fruit, bool price);

// A hint's paragraphs in a box as wide as they need, up to `width` pixels.
class HintBox {
 public:
  static constexpr int kWidth = 200;

  HintBox(GameFont& font, std::vector<std::string> paragraphs, int width = kWidth);
  // The box's size: its right and bottom edges are this far from its left
  // and top ones.
  int width() const { return box_; }
  int height() const { return height_; }
  // Draws it with its corner at (x, y) of the screen and returns where it is.
  Pane draw(Image8& screen, int x, int y) const;

 private:
  GameFont& font_;
  std::vector<std::string> paragraphs_;
  int text_;  // the width the text is wrapped to
  int box_ = 0;
  int height_ = 0;
};

}  // namespace oa
