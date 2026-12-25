#pragma once
// The map in the main window as the user sees it: a timer draws it many times a second, and the right mouse button drags it.
#include <cstdint>

namespace pc2::sim {
struct Game;
struct Map;
namespace gui { enum class Note : int32_t; }

void draw_map_picture(Game&);                               // the timer's function; also after every move of the mouse while it drags
void draw_ranges(Game&, Map&);                              // rings of dots: how far the advertising of the branches reaches
struct MouseMove { int32_t x, y, dx, dy; };                 // what a canvas tells with the notes of the mouse
void drag_map(Game&, int32_t element, gui::Note, const MouseMove&);
} // namespace pc2::sim
