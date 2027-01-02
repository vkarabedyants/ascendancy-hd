// The original authors' mistakes put right by `Session::fixes` (`--fixes`),
// and the original's rules without it: Alien Hospitality, Ungooma's ability,
// the ranking of the races by their fleets. Whole games the AI plays with
// the fixes on (OA_DATA install; `[.fixes-play]`, by hand, longer ones with
// and without them).

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

#include "game/cosmos.h"
#include "game/new_game.h"
#include "game/planet.h"
#include "game/race.h"
#include "game/save.h"
#include "game/session.h"
#include "game/ship.h"
#include "game/variant.h"
#include "game_oracle.h"

namespace oa::game {
namespace {

constexpr std::uint8_t kAlienHospitality = 31;
constexpr std::uint8_t kUngoomaAbility = 11;

// A new game of `races` races, seed `seed`.
void new_game(Session& session, std::int32_t seed, std::int16_t races = 5) {
  const CosmosTxt txt{.stars = 50, .races = races, .seed = seed, .species = {}};
  program_start(session, 0, &txt, /*resume_exists=*/false);
  NewGameSetup setup;
  setup.activate(session);
  setup.begin(session);
}

Planet& home_of(Session& session, std::uint8_t race) {
  Cosmos& cosmos = session.game->cosmos;
  const auto it = std::find_if(cosmos.planets.begin(), cosmos.planets.end(),
                               [&](const Planet& p) { return p.owner == race; });
  REQUIRE(it != cosmos.planets.end());
  return *it;
}

Ship& put_ship(Session& session, std::size_t slot, std::int16_t owner, std::uint8_t hull) {
  Cosmos& cosmos = session.game->cosmos;
  Ship& ship = cosmos.ships.at(slot);
  REQUIRE(ship.owner == -1);
  ship_init(session, ship, hull);
  ship.owner = owner;
  ++cosmos.ship_count;
  return ship;
}

TEST_CASE("Alien Hospitality improves relations with the fixes only", "[game][fixes]") {
  OA_REQUIRE_TABLES(t);
  // For the owner of the planet, the player or not.
  for (const std::uint8_t owner : {std::uint8_t{0}, std::uint8_t{2}}) {
    for (const bool fixes : {false, true}) {
      Session session(*t);
      new_game(session, 1);
      session.fixes = fixes;
      Cosmos& cosmos = session.game->cosmos;
      Planet& planet = home_of(session, owner);
      planet.project_item = kAlienHospitality;
      planet.project_square = kNoSquare;
      planet.industry = 34;
      for (std::size_t r = 0; r < 5; ++r) {
        cosmos.races[r].relation[owner] = kPeace;
        cosmos.races[r].attitude[owner] = 500;
      }
      cosmos.races[1].relation[owner] = kNotMet;
      cosmos.races[3].attitude[owner] = 948;
      cosmos.races[4].attitude[owner] = 980;
      const std::size_t friendly = owner == 0 ? 2 : 0;
      INFO("owner " << int{owner} << " fixes " << fixes);
      cosmos.day = 19;
      planet_daily_update(session, planet);
      CHECK(cosmos.races[friendly].attitude[owner] == 500);
      cosmos.day = 20;
      planet.industry = 34;
      planet_daily_update(session, planet);
      CHECK(cosmos.races[friendly].attitude[owner] == (fixes ? 504 : 500));
      CHECK(cosmos.races[1].attitude[owner] == 500);                    // not met
      CHECK(cosmos.races[owner].attitude[owner] == 500);                // itself
      CHECK(cosmos.races[3].attitude[owner] == (fixes ? 950 : 948));    // the ceiling
      CHECK(cosmos.races[4].attitude[owner] == 980);                    // above it already
      CHECK(planet.project_item == kAlienHospitality);                  // goes on
      // Another project does nothing of the kind.
      planet.project_item = kNoItem;
      planet_daily_update(session, planet);
      CHECK(cosmos.races[friendly].attitude[owner] == (fixes ? 504 : 500));
    }
  }
}

TEST_CASE("Ungooma's ability turns back every ship on a lane with the fixes", "[game][fixes]") {
  OA_REQUIRE_TABLES(t);
  for (const bool fixes : {false, true}) {
    Session session(*t);
    new_game(session, 1);
    session.fixes = fixes;
    Cosmos& cosmos = session.game->cosmos;
    REQUIRE(cosmos.ship_count == 0);
    // Two ships on lane 0, toward each end, the slots before the second free.
    Ship& first = put_ship(session, 0, 1, 0);
    Ship& last = put_ship(session, kMaxShips - 1, 2, 1);
    for (Ship* ship : {&first, &last}) {
      ship->location_kind = ShipLocation::kLane;
      ship->location = 0;
      ship->position = {100.0F, ship == &first ? 0.0F : 1.0F, 0.0F};
    }
    Race& race = cosmos.races[0];
    race.ability = kUngoomaAbility;
    race.ability_charge = 10000;
    REQUIRE(race_use_special_ability(session, race, true));
    INFO("fixes " << fixes);
    CHECK(first.location_kind == ShipLocation::kSystem);
    CHECK(first.location == cosmos.lanes[0].star_b);
    CHECK(last.location_kind == (fixes ? ShipLocation::kSystem : ShipLocation::kLane));
    if (fixes) {
      CHECK(last.location == cosmos.lanes[0].star_a);
    }
  }
}

TEST_CASE("races are ranked by the size of their fleets with the fixes", "[game][fixes]") {
  OA_REQUIRE_TABLES(t);
  for (const bool fixes : {false, true}) {
    Session session(*t);
    new_game(session, 1);
    session.fixes = fixes;
    Cosmos& cosmos = session.game->cosmos;
    // Race 0: three small ships. Race 1: an enormous and a large one.
    for (const std::size_t slot : {0, 1, 2}) {
      put_ship(session, slot, 0, 0);
    }
    put_ship(session, 7, 1, 3);
    put_ship(session, 9, 1, 2);
    cosmos_rank_races(session);
    INFO("fixes " << fixes);
    CHECK(race_fleet_size(cosmos, cosmos.races[0]) == 3);
    CHECK(race_fleet_size(cosmos, cosmos.races[1]) == 7);
    CHECK(cosmos.ranks[0].fleet == 3);
    CHECK(cosmos.ranks[1].fleet == (fixes ? 7 : 2));
    CHECK(cosmos.ranks[0].rank == (fixes ? 1 : 0));
    CHECK(cosmos.ranks[1].rank == (fixes ? 0 : 1));
    CHECK(cosmos.ranks[2].rank == 2);
  }
}

// Plays `days` days of a new game by the AI alone; returns its last save.
std::vector<std::uint8_t> play(const GameTables& tables, Variant variant, bool fixes, std::int32_t seed, int days,
                               std::string* report = nullptr) {
  Session session(tables);
  session.game->variant = variant;
  session.autoplay = true;
  session.fixes = fixes;
  new_game(session, seed, 7);
  Cosmos& cosmos = session.game->cosmos;
  while (cosmos.day < days) {
    cosmos_next_turn(session);
    session.events.take();
  }
  if (report != nullptr) {
    int wars = 0;
    int alive = 0;
    for (std::size_t r = 0; r < static_cast<std::size_t>(cosmos.race_count); ++r) {
      const Race& race = cosmos.races[r];
      alive += race.extinct == -1 ? 0 : 1;
      for (std::size_t o = 0; o < r; ++o) {
        wars += race.extinct != -1 && cosmos.races[o].extinct != -1 && race.relation[o] == kWar ? 1 : 0;
      }
      *report += ' ' + std::to_string(race_count_planets(cosmos, race)) + '/' +
                 std::to_string(race_ship_count(cosmos, race)) + '/' + std::to_string(race_fleet_size(cosmos, race));
    }
    *report += " alive " + std::to_string(alive) + " wars " + std::to_string(wars);
  }
  session.window_state.assign(kWindowStateSize, 0);
  return serialize_save(save_game(session));
}

TEST_CASE("the AI plays whole games with the fixes", "[game][fixes]") {
  OA_REQUIRE_TABLES(t);
  for (const VariantInfo& v : kVariants) {
    INFO(v.key);
    // The save after them is a sound one, and the game repeats itself.
    const std::vector<std::uint8_t> save = play(*t, v.variant, true, 3, 300);
    CHECK(parse_save(save).day == 300);
    CHECK(play(*t, v.variant, true, 3, 300) == save);
  }
}

TEST_CASE("long games with and without the fixes", "[.fixes-play]") {
  OA_REQUIRE_TABLES(t);
  const char* variant = std::getenv("OA_VARIANT");
  const char* days = std::getenv("OA_DAYS");
  const Variant v = parse_variant(variant != nullptr ? variant : "standard").value();
  for (const std::int32_t seed : {1, 2, 3, 4}) {
    for (const bool fixes : {false, true}) {
      std::string report;
      play(*t, v, fixes, seed, days != nullptr ? std::atoi(days) : 2000, &report);
      std::cout << variant_info(v).key << " seed " << seed << (fixes ? " fixes " : " before") << report << '\n';
    }
  }
}

}  // namespace
}  // namespace oa::game
