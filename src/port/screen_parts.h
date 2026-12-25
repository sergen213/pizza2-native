#pragma once
#include <cstdint>
#include <span>

namespace pc2::sim { struct Archives; struct Building; struct Portraits; struct Surface; }
namespace pc2::port {
struct Replacement;
void create_portraits(sim::Portraits&, sim::Surface& screen, sim::Archives&);
void draw_building_site(uint32_t picture, uint32_t surface); // that of game/internal.h, for files in which game() is the running game
// One letter for each building until the user has read it. The numbers are those of Message.
void tell_of_attack(sim::Building&, int32_t statement, int32_t view, int32_t page);
std::span<const Replacement> screen_part_functions();
} // namespace pc2::port
