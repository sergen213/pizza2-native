#pragma once
// Where the door of each kind of house is, by its picture.
#include <cstdint>
#include <span>
#include "sim/building.h"

namespace pc2::sim {
struct Entrance { int32_t sprite, x, y, facing; };      // of a building with this picture; x, y from its middle; facing -1: none
std::span<const Entrance> entrances();
BuildingType type_by_sprite(int32_t sprite);            // of a building on a new map; Any: the picture is no building
} // namespace pc2::sim
