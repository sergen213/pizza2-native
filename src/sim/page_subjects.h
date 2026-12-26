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

// Questions whose "yes" is costly remember what they were asked about. While one is open the lists behind it can change without the user: somebody
// leaves, and another one stands in his line; the last restaurant closes, and the next one is shown; a competitor builds on the plot. The original
// then takes "yes" for whatever is there now. Here it is for the one that was meant, or for nobody when he is gone.
void question_was_asked(Window page, int32_t yes);
void question_was_answered();                               // with yes; the page hears of it later
void question_was_closed();
void question_follows_user();                               // he went on to another one on the page himself, and means that one: as in the original
} // namespace pc2::sim
