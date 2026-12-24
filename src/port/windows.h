#pragma once
#include <span>
#include "runtime/guest.h"
#include "sim/window.h"

namespace pc2::port {
struct WindowFunction { sim::Window window; guest::addr builder, handler; }; // original code: builds the window; receives its events
std::span<const WindowFunction> window_functions();             // in the order of sim::Window
void prepare_windows();                                         // before the first build_window(); part of install_windows()
guest::addr build_window(sim::Window, uint32_t& number);        // the window object, or 0
} // namespace pc2::port
