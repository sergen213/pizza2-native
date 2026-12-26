#pragma once
// What a page shows can go away while it is open: the restaurant is given up, the employee is dismissed, the competitor is bankrupt. The page hears
// of it by a message, and messages wait in a queue. A click that is delivered first would work with something that does not exist any more; the
// original crashes then. Such a click was meant for what is gone, so nothing happens instead of something with whatever is shown next.
#include <cstdint>
#include "sim/gui_element.h"
#include "sim/window.h"

namespace pc2::sim {
struct Restaurant;
bool is_open(const Restaurant*);                            // some company has it. The pointer may be one to a restaurant that was deleted
bool has_subject(Window);                                   // there is what the page would be about, so it can be filled
bool is_too_late(Window, int32_t id, gui::Note);            // this message is for something that is gone
} // namespace pc2::sim
