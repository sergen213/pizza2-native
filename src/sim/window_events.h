#pragma once
// What the windows of the game do. Every kind of window has one function that is told what happens in it. The table in
// src/port/views.cpp says which function belongs to which window.
#include "sim/gui_window.h"

namespace pc2::sim {
using WindowEvent = void (*)(gui::Window&, int32_t id, gui::Note, uint32_t value); // id: of the element, or an Answer. The value depends on the note

// The ids of Note::Answer: what the game's own windows tell each other.
constexpr int32_t answer(int32_t number) { return -100'000 + number; }
enum Answer : int32_t {
    kLeaveProgram = answer(27),                 // the question of the options was answered with yes
    kShowRecipe = answer(47),                   // to the window of the recipes; value: which one, -1: none
    kDoYouTakeKey = answer(73),                 // as a note: id is a key; value: where to write 1 for yes
    kHelpWasRead = answer(79),
    kStatisticsPageChanges = answer(89),
    kCityChosen = answer(111),                  // to the page of a free game, from its list
    kFirstGoalChosen = answer(112),             // and the next two
    kTabsHaveChanged = answer(127),             // something that decides which tabs there are
    kRestaurantTabsHaveChanged = answer(149),
    kDeleteGame = answer(155),                  // as a note: a question of the main menu was answered with id
    kFurnishingEnds = answer(156),              // to the page of a restaurant
};

// view_dialogs.cpp
void on_help_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_message_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
// view_options.cpp
void on_sound_options_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
} // namespace pc2::sim
