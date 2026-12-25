#pragma once
#include <span>
#include "port/replacement.h"
#include "sim/gui_ports.h"

namespace pc2::port {
std::span<const Replacement> toolkit_functions();
sim::gui::Drawing& original_drawing();          // the drawing functions of the original
void connect_films();                           // the film player that comes with the game
} // namespace pc2::port
