#pragma once
#include <cstdint>
#include <span>

namespace pc2::port {
struct Replacement;
void draw_building_site(uint32_t picture, uint32_t surface); // that of game/internal.h, for files in which game() is the running game
std::span<const Replacement> screen_part_functions();
} // namespace pc2::port
