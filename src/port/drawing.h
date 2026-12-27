#pragma once
// Drawing, see drawing.cpp.
#include <span>
#include "port/replacement.h"
#include "sim/drawing_ports.h"

namespace pc2::port {
std::span<const Replacement> drawing_functions();       // sprites, fonts, pictures and surfaces
std::span<const Replacement> map_drawing_functions();   // the view of a map
void connect_drawing(); // lets native functions call each other; functions that somebody hooks later are still called through their address
sim::DrawingPorts& drawing_ports();
} // namespace pc2::port
