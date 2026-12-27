#pragma once
// The start of the program and of a game, see start.cpp.
#include <span>
#include "port/replacement.h"

namespace pc2::port {
std::span<const Replacement> start_functions();
void connect_start();
} // namespace pc2::port
