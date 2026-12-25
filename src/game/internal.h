#pragma once
#include <cstdint>
#include "runtime/guest.h"

namespace pc2::game {
// Well-known objects of the verified build.
constexpr guest::addr kGame = 0x57c670;   // current game or 0
constexpr guest::addr kMenu = 0x57c5e0;   // menu system: input ring, windows
constexpr uint32_t kView = 0x290, kNextView = 0x2dc;

// Runs on the game's main thread between two passes of its main loop: no menu callback active, no lock held.
void main_loop_pass();
void main_menu_pass();
// For the native loops, which the lists of callers in timing.cpp do not know. They wait for input, but not longer than a picture, and
// tell what the passes above need to know. true: the program ends.
bool wait_in_main_menu();
bool wait_in_game();
bool plays_opening();                      // the films at the start
// Instead of a room that is being built or torn down; the wide view has another place for it. Everything that draws it calls this.
void draw_building_site(guest::addr picture, guest::addr surface, int y);
int extra_pizza_width();                  // of the pizza editor in the wide view; widescreen.cpp
void install_input();                     // part of install_timing()

// ---- measurements and test switches ----
struct RedrawStats { uint64_t count, total_ns, max_ns; };
RedrawStats redraw_stats(bool reset);
void set_redraw_period(int ms);           // real milliseconds between city redraws; 16 by default
int64_t game_time_ns();                   // the clock that set_speed() scales
void stop_game_time(int64_t ns);          // comparisons: it stands still at this time
bool wait_game_time(uint32_t handle, uint32_t ms); // waits on that clock; true: the object was signalled or the program ends
void wait_for_input(uint32_t ms);         // real time, or until there is some
void input_arrived();                     // after a message for the game's window, on its thread
} // namespace pc2::game
