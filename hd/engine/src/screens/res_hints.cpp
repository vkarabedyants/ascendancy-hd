#include "screens/res_hints.h"

#include <algorithm>
#include <array>
#include <format>
#include <initializer_list>
#include <string_view>

#include "game/state.h"
#include "gfx/font.h"
#include "ui/gwindow.h"
#include "ui/tr.h"

namespace oa {

namespace {

constexpr std::uint16_t kResearchLargeHull = 19;
constexpr std::uint16_t kResearchGiganticHull = 31;
constexpr std::size_t kItemShip = 23;
constexpr std::size_t kItemAutomation = 35;

// The gizmo categories of `gizmos.txt`, by number.
constexpr std::array<std::string_view, 6> kCategories = {"@weapon",  "@shield",    "@drive",
                                                         "@scanner", "@generator", "@special"};
constexpr std::uint8_t kSpecial = 5;
constexpr std::uint8_t kGenerator = 4;
// GZ_PASSIVE of `gizmos.txt`: a device that works by being there. The rules
// charge no power for it and test no range, whatever the table says.
constexpr std::uint16_t kPassive = 1U << 7;

constexpr int kHintMargin = 6;
constexpr int kHintGap = 4;  // between the paragraphs
constexpr std::uint8_t kHintFrame = 0x6c;

// The translation's phrase `key` with its `%d` replaced by `numbers`, in
// order.
std::string phrase(std::string_view key, std::initializer_list<int> numbers) {
  std::string out(tr_phrase(key));
  std::size_t at = 0;
  for (const int n : numbers) {
    at = out.find("%d", at);
    if (at == std::string::npos) {
      break;
    }
    const std::string digits = std::to_string(n);
    out.replace(at, 2, digits);
    at += digits.size();
  }
  return out;
}

// Adds `part` to the list `out`.
void add(std::string& out, const std::string& part, std::string_view separator = ", ") {
  if (!part.empty()) {
    out += out.empty() ? part : std::string(separator) + part;
  }
}

// The Windows-1251 text with its first letter a capital.
std::string capital(std::string text) {
  if (!text.empty()) {
    auto c = static_cast<unsigned char>(text[0]);
    if ((c >= 'a' && c <= 'z') || c >= 0xe0) {
      c = static_cast<unsigned char>(c - 0x20);
    } else if (c == 0xb3 || c == 0xba || c == 0xbf || c == 0xb4) {
      constexpr std::array<std::array<unsigned char, 2>, 4> kPairs = {{{0xb3, 0xb2}, {0xba, 0xaa}, {0xbf, 0xaf}, {0xb4, 0xa5}}};
      for (const auto& p : kPairs) {
        if (p[0] == c) {
          c = p[1];
          break;
        }
      }
    }
    text[0] = static_cast<char>(c);
  }
  return text;
}

}  // namespace

bool research_hints() { return !tr_phrase("@next").empty(); }

std::vector<Fruit> research_fruits(const game::GameTables& tables, std::uint16_t item, const std::string& small_hulls,
                                   const std::string& large_hull, const std::string& gigantic_hull) {
  std::vector<Fruit> out;
  for (std::size_t i = 0; i < game::PlanItemTable::kItems; ++i) {
    if (tables.planitems.items[i].research_requirement == item) {
      out.push_back({Fruit::Kind::kItem, i, i == kItemShip ? small_hulls : tables.planitems.items[i].name});
    }
  }
  for (std::size_t i = 0; i < game::kGizmoCount; ++i) {
    if (tables.gizmos[i].research_requirement == item) {
      out.push_back({Fruit::Kind::kGizmo, i, tables.gizmos[i].name});
    }
  }
  if (item == kResearchLargeHull) {
    out.push_back({Fruit::Kind::kHull, 2, large_hull});
  } else if (item == kResearchGiganticHull) {
    out.push_back({Fruit::Kind::kHull, 3, gigantic_hull});
  }
  return out;
}

std::string fruit_effect(const game::GameTables& tables, const Fruit& fruit) {
  std::string out;
  switch (fruit.kind) {
    case Fruit::Kind::kItem: {
      const game::PlanItem& p = tables.planitems.items.at(fruit.index);
      for (const auto& [key, value] : {std::pair{"@industry", p.industry}, std::pair{"@research", p.research},
                                       std::pair{"@prosperity", p.prosperity}, std::pair{"@population", p.max_population}}) {
        if (value != 0) {
          add(out, phrase(key, {value}));
        }
      }
      out = capital(std::move(out));
      if (!out.empty()) {
        out += '.';
      }
      add(out, std::string(tr_phrase(std::format("@item {}", fruit.index))), " ");
      break;
    }
    case Fruit::Kind::kGizmo: {
      const game::Gizmo& g = tables.gizmos.at(fruit.index);
      if (g.category < kSpecial) {
        // Weapons: damage, range; shields, drives: strength; scanners:
        // range, strength; generators: the power they give.
        const bool ranged = g.category == 0;
        const bool scanner = g.category == 3;
        out = ranged                       ? phrase(kCategories[0], {g.level, g.range})
              : scanner                    ? phrase(kCategories[3], {g.range, g.level})
              : g.category == kGenerator ? phrase(kCategories[4], {g.power})
                                           : phrase(kCategories[g.category], {g.level});
      }
      add(out, phrase(std::format("@gizmo {}", fruit.index), {g.special1, g.special2}), " ");
      break;
    }
    case Fruit::Kind::kHull:
      out = tr_phrase(std::format("@hull {}", fruit.index));
      break;
  }
  return out;
}

std::string fruit_price(const game::GameTables& tables, const Fruit& fruit) {
  std::string out;
  if (fruit.kind == Fruit::Kind::kItem) {
    const game::PlanItem& p = tables.planitems.items.at(fruit.index);
    if (fruit.index == kItemShip || (p.flags & game::kItemContinuous) != 0) {
      return out;
    }
    add(out, phrase("@cost", {p.cost}));
    if (p.used_population != 0 && fruit.index != kItemAutomation &&
        (p.flags & (game::kItemNoPopulation | game::kItemWholePlanet)) == 0) {
      add(out, phrase("@workers", {p.used_population}));
    }
  } else if (fruit.kind == Fruit::Kind::kGizmo) {
    const game::Gizmo& g = tables.gizmos.at(fruit.index);
    add(out, phrase("@cost", {g.industry}));
    const bool passive = g.category == kSpecial && (g.flags & kPassive) != 0;
    if (g.power != 0 && g.category != kGenerator && !passive) {
      add(out, phrase("@power", {g.power}));
    }
    if (g.category == kSpecial && g.range != 0 && !passive) {
      add(out, phrase("@range", {g.range}));
    }
    if (g.uses != 0) {
      add(out, phrase("@uses", {g.uses}));
    }
  }
  return out.empty() ? out : capital(std::move(out)) + '.';
}

std::string research_next(const game::Research& research, std::uint16_t item) {
  std::string names;
  for (std::uint16_t i = 0; i < research.count; ++i) {
    for (const std::uint8_t pre : research.items.at(i).prereqs) {
      if (pre == 0xff) {
        break;
      }
      if (pre == item) {
        add(names, std::string(game::name_view(research.items[i].name)));
        break;
      }
    }
  }
  return names.empty() ? names : std::string(tr_phrase("@next")) + ' ' + names + '.';
}

std::string fruit_hint(const game::GameTables& tables, const Fruit& fruit, bool price) {
  std::string text = std::string(kHintName) + fruit.name;
  if (const std::string effect = fruit_effect(tables, fruit); !effect.empty()) {
    text += '\n' + std::string(kHintText) + effect;
  }
  if (const std::string cost = price ? fruit_price(tables, fruit) : std::string(); !cost.empty()) {
    text += '\n' + std::string(kHintMinor) + cost;
  }
  return text;
}

HintBox::HintBox(GameFont& font, std::vector<std::string> paragraphs, int width)
    : font_(font), paragraphs_(std::move(paragraphs)), text_(width - 2 * kHintMargin), height_(2 * kHintMargin - kHintGap) {
  int widest = 0;
  for (const std::string& p : paragraphs_) {
    int w = 0;
    height_ += font_.wrapped_height(p, text_, &w) + kHintGap;
    widest = std::max(widest, w);
  }
  box_ = widest + 2 * kHintMargin + 1;
}

Pane HintBox::draw(Image8& screen, int x, int y) const {
  const Pane frame{x, y, x + box_, y + height_};
  vfx_pane_wipe(screen, frame, kHintFrame);
  vfx_pane_wipe(screen, Pane{frame.x0 + 1, frame.y0 + 1, frame.x1 - 1, frame.y1 - 1}, GWindow::kBackColor);
  font_.pane() = frame;
  int top = kHintMargin + 1;
  for (const std::string& p : paragraphs_) {
    top += font_.draw_wrapped(screen, kHintMargin + 1, top, p, 0, kDefault, 0xff, text_) + kHintGap;
  }
  return frame;
}

}  // namespace oa
