// The research screen's hints: in a few words, what a technology and the
// buildings, devices and hulls it allows give. The words are those of the
// translation file (`ui/tr.h`, its `@` lines; without them there are no
// hints, and the screen is the original's), the numbers those of the game's
// tables, so that a hint cannot disagree with the rules.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "game/tables.h"

namespace oa::game {
struct Research;
}  // namespace oa::game

namespace oa {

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

}  // namespace oa
