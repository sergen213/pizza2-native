#pragma once
// What this version does in another way than the original: hooks on native functions, set before the game starts. A function does nothing when its
// setting is off.
#include <atomic>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include "core/config.h"

namespace pc2::game {
// timing.cpp: redraw period, input latency, lost clicks, speed control
void install_timing(const Settings&);
void set_speed(double multiplier);          // 1 = original; applies to clock, entities, walking and computer players alike
double speed();
inline std::atomic<int64_t> town_drawing_began{0};  // steady clock, ns: the picture of the town or restaurant that is drawn now, or the last one
inline std::atomic<int64_t> town_drawing_took{0};   // ns: the last finished one
// Any thread, does not wait: the game draws its town or restaurant now, or as soon as it has drawn the present picture. While a window asks again
// and again it is drawn only then. Otherwise it is drawn every 16 ms.
void ask_for_town();

// fixes.cpp: crashes of the original program
void install_fixes();

// scroll.cpp: map scrolling with the screen edge, W A S D or a controller stick; the original only drags with the right button
void install_scroll(const Settings&);
void set_scroll(float x, float y);          // direction and strength, -1..1, from the window; any thread

// widescreen.cpp
// Logical guest width (even, >= 800) for a window of this shape; 800 when the setting is Aspect::Original.
int logical_width(const Settings&, int window_w, int window_h);
// Pictures that continue the background of a page to both sides; RGB565, placed on its original 800x600 screen. Names:
// "bg002" pizza editor, "bg003" statistics, "op_back.<city>" computer page. The game draws them itself.
struct SceneArt { int x = 0, y = 0, width = 0, height = 0; std::vector<uint16_t> pixels; };
using SceneLoader = std::function<std::vector<SceneArt>(const std::string& name)>; // called on the guest's main thread
// No-op at 800. City and restaurant always use the width; the pages above only when the loader has their pictures.
void install_widescreen(int logical_width, SceneLoader = {});
// What the presenter shows: guest columns [x, x+w) of the picture, centred. Fixed 4:3 screens return {0, 800}.
// It changes on the guest thread just before Host::present receives the first picture of the new screen, so read it
// there and keep it with that picture. The pointer's guest column is its shown column + x, limited to the view; send a
// mouse move when the view changes, because a resting pointer is then over another column.
struct View { int x = 0, w = 800; bool wide = false; bool operator==(const View&) const = default; };
View current_view();                        // any thread
bool playing_film();                        // full-screen movie; any thread

// saves.cpp: atomic save files, quick save/load, load validation
void install_saves(const Settings&);
bool in_game();                             // a game is running and accepts commands; any thread
void request_quick_save();                  // executed by the game's own thread at a safe point
void request_quick_load();
} // namespace pc2::game
