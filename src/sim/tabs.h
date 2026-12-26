#pragma once
#include <cstdint>
#include "sim/gui_element.h"

namespace pc2::sim {
namespace gui { struct Window; }
// The rows of buttons that choose a page of recipes, statistics or options, as functions that are told what happens in their windows. value: not used.
void on_recipe_tabs_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_statistics_tabs_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_option_tabs_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
} // namespace pc2::sim
