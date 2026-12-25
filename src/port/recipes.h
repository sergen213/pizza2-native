#pragma once
#include "port/replacement.h"

namespace pc2::port {
// The groups of functions that install_recipes() puts in place, also those that stay original for speed.
std::span<const Replacement> employee_functions();
std::span<const Replacement> building_functions();
std::span<const Replacement> city_functions();
void connect_recipes();
void set_employee_ports();
void set_building_ports();
void set_city_ports();
std::span<const Replacement> system_functions();
void set_system_ports();
// The time that the game speed scales. Comparisons replace it.
extern uint32_t (*game_ms)();
extern void (*wait_game_ms)(uint32_t event, uint32_t ms);
} // namespace pc2::port
