#pragma once
// Helpers of the files about people.
#include "sim/game.h"
#include "sim/person.h"
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/furniture.h"
#include "sim/game_people.h"
#include "sim/game_queries.h"
#include "sim/lock.h"
#include "sim/map_ports.h"
#include "sim/messages.h"
#include "sim/motions.h"
#include "sim/ingredient.h"
#include "sim/new_list.h"
#include "sim/player.h"
#include "sim/recipe.h"
#include "sim/restaurant.h"
#include "sim/sound.h"
#include "sim/warehouse.h"
#include "sim/window_events.h"
#include "sim/window_ports.h"

namespace pc2::sim {
// Noises in the restaurant that the player looks at.
enum class Noise : int32_t {
    FireBomb = 0x1c, SeatBreaks = 0x1d, ThingBreaks = 0x1e, Death = 0x1f, HitMedium = 0x20, Gnawing = 0x21, Cockroach = 0x22, HitHeavy = 0x23, Smashing = 0x24,
    Scream26 = 0x26, Scream27 = 0x27, HitByThug = 0x28, HitLight = 0x29, Harassing = 0x2a, Graffiti = 0x2b, Rat = 0x2c, StinkBomb = 0x2d,
    GangsterDies = 0x2e, Cleaning = 0x2f, StockDelivered = 0x30, PlateOnTable = 0x31, Cooking = 0x32, Spraying = 0x33,
};
enum class CitySound : int32_t { Explosion = 0x1b, HitMedium = 0x20, HitHeavy = 0x23, HitByThug = 0x28, HitLight = 0x29 };

// What an explosion does to the building it hides.
enum class Blast : int32_t { Ruin = 1, Headquarters = 2, Warehouse = 3 };

inline void play(Restaurant& r, Noise n) { window_ports().sound().play_in_restaurant(&r, int32_t(n)); }

inline Person* person(int32_t id) { return game().people().at<Person>(id); }
inline Person* visitor(Building& b, int32_t i) { return person(int32_t(b.visitors().find(i))); }

// Ways inside restaurants and beside the streets.
inline Node* footpath(Map& m, int32_t index) { return m.node(Graph::Footpaths, index); }
inline Node* footpath_at(Map& m, int32_t cell) { return footpath(m, m.cell(cell)->state->node); }
inline Cell* cell_under(Map& m, Point on_map) { return m.cell_at(on_map.x, on_map.y, Map::From::Map); }
} // namespace pc2::sim
