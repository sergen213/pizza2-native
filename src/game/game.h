#pragma once
// Changes to the original program, applied after the executable is mapped and before it starts. Each function owns its
// addresses, verifies the original bytes (guest::patch does) and does nothing when its setting is off.
#include <atomic>
#include "core/config.h"

namespace pc2::game {
// timing.cpp: redraw period, input latency, lost clicks, speed control
void install_timing(const Settings&);
void set_speed(double multiplier);          // 1 = original; applies to clock, entities, walking and computer players alike
double speed();

// widescreen.cpp
// Logical guest width (even, >= 800) for a window of this shape; 800 when the setting is Aspect::Original.
int logical_width(const Settings&, int window_w, int window_h);
void install_widescreen(int logical_width); // no-op at 800
// What the presenter shows: guest columns [x, x+w) of the picture, centred. Fixed 4:3 screens return {0, 800}.
struct View { int x = 0, w = 800; bool wide = false; };
View current_view();                        // any thread

// saves.cpp: atomic save files, quick save/load, load validation
void install_saves(const Settings&);
bool in_game();                             // a game is running and accepts commands; any thread
void request_quick_save();                  // executed by the game's own thread at a safe point
void request_quick_load();
} // namespace pc2::game
