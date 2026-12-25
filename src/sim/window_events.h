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
    kPlaceWasChosen = answer(116),
    kNameWasTyped = answer(134),
    kPersonWasChosen = answer(135),
    // To the window of a restaurant
    kRestaurantIsGone = answer(2),
    kShowFirstPage = answer(9), kShowFirstPage2 = answer(119), kShowFirstPage3 = answer(143),
    kManagerHasChanged = answer(13),
    kRestaurantWasRenamed = answer(54),
    kRestaurantWasChosen = answer(81),          // from the list
    kShowRecipe = answer(102),                  // the value is the recipe
    kShowBuilding = answer(120), kShowBuilding2 = answer(121),      // the value is the building
    kPersonIsGone = answer(124),                // the one that a page is about
    kVisitBuilding = answer(130),
    kTabsHaveChanged = answer(137),
    kStarsHaveChanged = answer(140),
    kExtensionBegins = answer(154),
    // To its pages
    kOtherRestaurant = answer(82),              // the value is its number

    kLeaveProgram = answer(27),                 // the question of the options was answered with yes
    kHelpWasRead = answer(79),
    kFurnishingEnds = answer(156),              // to the page of a restaurant
};

// view_dialogs.cpp
void on_help_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_message_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
// view_restaurant.cpp
void on_restaurant_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
// view_options.cpp
void on_sound_options_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
} // namespace pc2::sim
