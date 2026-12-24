#pragma once
#include <cstdint>
#include <span>

namespace pc2::sim {
struct Entrance { int32_t sprite, x, y, facing; };      // of a building with this picture; x, y from its middle; facing -1: none
std::span<const Entrance> entrances();
} // namespace pc2::sim
