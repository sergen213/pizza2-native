#pragma once
#include <span>
#include "port/replacement.h"
#include "port/windows.h"
#include "sim/window_events.h"

namespace pc2::port {
// The native event function of a kind of window, in the place of the original's. So every window gets it, whoever opens it, and whoever
// watches the original's address still sees every event. The bytes are the first ones of the original.
template <sim::WindowEvent Fn> Replacement events(sim::Window w, const char* name, std::array<uint8_t, 5> expected) {
    return plain<Fn>(window_functions()[size_t(w)].handler, name, expected);
}
std::span<const Replacement> view_functions();
std::span<const Replacement> branch_view_functions();
std::span<const Replacement> town_view_functions();
std::span<const Replacement> object_view_functions();        // competitors, people, buildings and furniture
std::span<const Replacement> menu_view_functions();     // views_menus.cpp
} // namespace pc2::port
