#pragma once
// What the windows of the game do. Every kind of window has one function that is told what happens in it. The table in
// src/port/views.cpp says which function belongs to which window.
#include "sim/gui_window.h"

namespace pc2::sim {
using WindowEvent = void (*)(gui::Window&, int32_t id, gui::Note, uint32_t value); // id: of the element, or an Answer. The value depends on the note

// The ids of Note::Answer: what the game's own windows tell each other.
constexpr int32_t answer(int32_t number) { return -100'000 + number; }
enum Answer : int32_t {
    // To the page of a restaurant, or to the lists that were opened here
    kRestaurantGone = answer(2),
    kTrainSkill = answer(10), kTrainSpeed, kCure,           // questions about an employee
    kSloganChosen = answer(15), kIngredientChosen, kRivalChosen,
    kPosterPutUp = answer(18), kPosterChosen,
    kLoadGame = answer(21), kLoadFailed,
    kRestaurantsChanged = answer(23),                       // opened, or all of them by loading a game
    kNoSavedGames = answer(24), kReplaceGame, kSaveGame,
    kLeaveProgram = answer(27),                 // the question of the options was answered with yes
    kTownChosen = answer(74), kBuild, kCityLeft, kRentBuilding, kLeaveCity,
    kHelpWasRead = answer(79),
    kOtherStatistics = answer(80), kRestaurantChosen,
    kRestaurantShown = answer(82),                          // by another part of the screen; value: its id
    kRecipesOfChosen = answer(83), kQuarterChosen, kPeriodChosen,
    kEnterRestaurant = answer(86), kEnterWarehouse,         // value: where
    kMoneyMoved = answer(88), kRefreshStatistics,
    kDismiss = answer(90),
    kDayPassed = answer(100), kHourPassed,
    kPeopleMoved = answer(103),
    kWarehouseShown = answer(106),                          // value: its building
    kBuildingChosen = answer(116), kPublicBuildingShown, kBuildHere, kPageLeft,
    kRecruitCriminals = answer(122), kBuildingCancelled, kPageClosed,
    kNoPageMarked = answer(127), kWorkBegan, kExtensionBegan,
    kGuardPlace = answer(130), kBuildingRented,             // value: the building
    kTabsChanged = answer(137),
    kRewarded = answer(138), kPunished,
    kMayorPaid = answer(142),
    kDeleteGame = answer(155),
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
void on_sound_options_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
// view_headquarters.cpp
void on_headquarters_extension_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_syndicate_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_headquarters_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_guards_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
// view_town.cpp, view_town_buildings.cpp, view_town_advertising.cpp
void on_town_screen_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_town_balance_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_character_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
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
