#pragma once
// The screen and the messages of its window, see screen.cpp.
#include <span>
#include "port/replacement.h"
#include "sim/gui_menu.h"

namespace pc2::port {
std::span<const Replacement> screen_functions();
void connect_screen();
void set_message_receiver(sim::gui::MenuSystem*);   // for the messages of the game's window; null: nobody
void handle_window_message(uint32_t message, uint32_t first, uint32_t second); // on the thread of the window
} // namespace pc2::port
