#pragma once
// The screen of the town, see city_screen.cpp.
#include <span>
#include "port/replacement.h"

namespace pc2::port {
std::span<const Replacement> city_screen_functions();
} // namespace pc2::port
