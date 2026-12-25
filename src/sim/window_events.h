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
    kRecipeChosen = answer(102),                // the value is the recipe
    kShowBuilding = answer(120), kShowBuilding2 = answer(121),      // the value is the building
    kPersonIsGone = answer(124),                // the one that a page is about
    kVisitBuilding = answer(130),
    kRestaurantHasChanged = answer(137),
    kStarsHaveChanged = answer(140),
    kExtensionBegins = answer(154),
    // To its pages
    kOtherRestaurant = answer(82),              // the value is its number
    // To the page of a restaurant, or to the lists that were opened here
    kTrainSkill = answer(10), kTrainSpeed, kCure,           // questions about an employee
    kSloganChosen = answer(15), kIngredientChosen, kRivalChosen,
    kPosterPutUp = answer(18), kPosterChosen,
    kLoadChosenGame = answer(21), kLoadFailed,
    kRestaurantsChanged = answer(23),                       // opened, or all of them by loading a game
    kReplaceGame = answer(25), kSaveGame,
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
    kTownChosen = answer(74), kBuild, kCityLeft, kRentBuilding, kLeaveCity,
    kOtherStatistics = answer(80), kRestaurantChosen,
    kRestaurantShown = answer(82),                          // by another part of the screen; value: its id
    kRecipesOfChosen = answer(83), kQuarterChosen, kPeriodChosen,
    kEnterRestaurant = answer(86), kEnterWarehouse,         // value: where
    kMoneyMoved = answer(88),
    kDismiss = answer(90),
    kDayPassed = answer(100), kHourPassed,
    kPeopleMoved = answer(103),
    kWarehouseShown = answer(106),                          // value: its building
    kBuildingChosen = answer(116), kPublicBuildingShown, kBuildHere, kPageLeft,
    kRecruitCriminals = answer(122), kBuildingCancelled, kPageClosed,
    kWorkBegan = answer(128), kExtensionBegan,
    kGuardPlace = answer(130), kBuildingRented,             // value: the building
    kTabsChanged = answer(137),
    kRewarded = answer(138), kPunished,
    kMayorPaid = answer(142),
    kFurnishingEnds = answer(156),              // to the page of a restaurant
};

// view_dialogs.cpp
void on_help_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_message_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
// view_options.cpp, view_game_options.cpp, view_saves.cpp
void on_graphic_options_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_game_options_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_load_game_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_save_game_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_options_screen_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
// view_restaurant.cpp
void on_restaurant_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
// view_options.cpp
void on_sound_options_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
// view_headquarters.cpp
void on_headquarters_extension_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_syndicate_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_headquarters_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_guards_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
// view_town.cpp, view_town_buildings.cpp, view_town_advertising.cpp
void on_town_screen_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_town_balance_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_town_character_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_town_information_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_town_aims_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_town_administration_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_town_police_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_construct_building_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_rent_building_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_town_advertising_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
// view_statistics.cpp and those of its pages
void on_statistics_screen_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_balance_statistics_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_branch_statistics_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_company_statistics_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_staff_statistics_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_recipe_statistics_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
// view_glossary.cpp
void on_glossary_buildings_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_glossary_houses_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_glossary_icons_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_glossary_persons_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
} // namespace pc2::sim
