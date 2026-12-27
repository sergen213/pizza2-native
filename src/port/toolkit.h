#pragma once
// The window system, see toolkit.cpp.
#include <span>
#include "port/replacement.h"
#include "sim/gui_ports.h"

namespace pc2::port {
std::span<const Replacement> toolkit_functions();
void connect_films();                           // the film player that comes with the game
} // namespace pc2::port
