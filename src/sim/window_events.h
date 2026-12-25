#pragma once
// What the windows of the game do. Every kind of window has one function that is told what happens in it. The table in
// src/port/views.cpp says which function belongs to which window.
#include "sim/gui_window.h"

namespace pc2::sim {
using WindowEvent = void (*)(gui::Window&, int32_t id, gui::Note, uint32_t value); // id: of the element, or an Answer. The value depends on the note

// The ids of Note::Answer: what the game's own windows tell each other.
constexpr int32_t answer(int32_t number) { return -100'000 + number; }
enum Answer : int32_t {
    kNothingToLoad = answer(24),
    kLeaveProgram = answer(27),                 // the question of the options was answered with yes
    kHelpWasRead = answer(79),
    kFurnishingEnds = answer(156),              // to the page of a restaurant
};

// view_dialogs.cpp
void on_help_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_message_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
// view_options.cpp
void on_sound_options_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
} // namespace pc2::sim
