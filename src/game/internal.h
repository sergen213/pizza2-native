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
void install_input();                     // part of install_timing()

// ---- measurements and test switches ----
struct RedrawStats { uint64_t count, total_ns, max_ns; };
RedrawStats redraw_stats(bool reset);
void set_redraw_period(int ms);           // real milliseconds between city redraws; 16 by default
int64_t game_time_ns();                   // the clock that set_speed() scales
bool wait_game_time(uint32_t handle, uint32_t ms); // waits on that clock; true: the object was signalled or the program ends
void wait_for_input(uint32_t ms);         // real time, or until there is some
void input_arrived();                     // after a message for the game's window, on its thread
} // namespace pc2::game
