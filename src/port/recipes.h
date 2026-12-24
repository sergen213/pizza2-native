#pragma once
#include "port/replacement.h"

namespace pc2::port {
// The groups of functions that install_recipes() puts in place, also those that stay original for speed.
std::span<const Replacement> employee_functions();
std::span<const Replacement> building_functions();
std::span<const Replacement> city_functions();
void set_employee_ports();
void set_building_ports();
void set_city_ports();
} // namespace pc2::port
