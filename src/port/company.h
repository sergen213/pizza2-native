#pragma once
#include "port/replacement.h"
#include "sim/object.h"

namespace pc2::sim { struct Game; }
namespace pc2::port {
// What install_company() puts in place, also those that stay original for speed.
std::span<const Replacement> company_functions();
std::span<const Replacement> game_functions();
void install_game_ports();
bool load_game(sim::Game&, guest::addr stream, sim::Ptr<const char>& reached);  // reached: the part of the file, for the user when it is damaged
} // namespace pc2::port
