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
    kSloganChosen = answer(15),
    kPosterPutUp = answer(18), kPosterChosen,
    kLoadChosenGame = answer(21), kLoadFailed,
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
    kOtherStatistics = answer(80),
    kRecipesOfChosen = answer(83), kQuarterChosen, kPeriodChosen,
    kEnterRestaurant = answer(86), kEnterWarehouse,         // value: where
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
    // To the pages of restaurants and recipes: view_branch*.cpp, view_recipe*.cpp. From dialogs, with the chosen entry in Game::dialog_...
    kMusicChosen = answer(3),
    kColourChosen = answer(4),
    kStyleChosen = answer(5),
    kOvensChosen = answer(6),
    kRestaurantRenamed = answer(7),             // value: the name
    kRestaurantGivenUp = answer(8),
    kSkillCourse = answer(10),                  // is paid
    kSpeedCourse = answer(11),
    kTreatment = answer(12),
    kAdvertisedIngredientChosen = answer(16),
    kComparedRivalChosen = answer(17),
    kDeleteRecipe = answer(30),
    kRecipeTakenOff = answer(31),               // chosen from the menu
    kSaveRecipe = answer(32),
    kRecipeFileChosen = answer(33),
    kRecipeLoaded = answer(34),
    kRecipeNamed = answer(35),                  // value: the name
    kInventRecipe = answer(36),
    kRecipeForMenuChosen = answer(38),
    kMenuFileChosen = answer(39),
    kLoadMenu = answer(40),
    kSaveMenu = answer(41),
    kTakeOffMenu = answer(42),
    kMenuNamed = answer(43),                    // value: the name
    kDeleteUsedRecipe = answer(44),
    kKeepUsedRecipe = answer(45),
    kEditedRecipeChosen = answer(46),
    kDismissEmployee = answer(90),
    kLayFloor = answer(145),
    kChangeRoomStyle = answer(146),
    // News that windows and the game tell them
    kStaffHasChanged = answer(13),
    kRestaurantsHaveChanged = answer(23),
    kShowContestRecipe = answer(48),            // value: the recipe
    kCutFiner = answer(49),                     // the ingredient on the mouse; so do the next three
    kCutCoarser = answer(50),
    kDropIngredient = answer(51),
    kPlaceIngredient = answer(52),              // value: Point*
    kClearPizza = answer(53),
    kNameHasChanged = answer(54),               // of the restaurant or the recipe
    kTakeBackTopping = answer(55),
    kRepeatTopping = answer(56),
    kPricesHaveChanged = answer(71),
    kMenuHasChanged = answer(72),
    kMoneyHasChanged = answer(88),
    kDayHasPassed = answer(100),
    kHourHasPassed = answer(101),
    kGuestsHaveChanged = answer(103),
    kRecipeTabsHaveChanged = answer(137),
    kContestIsOver = answer(147),
    kCustomersHaveChanged = answer(132), kConditionHasChanged = answer(133),    // of a warehouse; of a piece of furniture
    kWarehouseIsGone = answer(141),
    kGuardsHaveChanged = answer(144),
    kStockWasDelivered = answer(148),
    // Commands of the tutorial and of keys: a click on something of the recipe windows
    kClickCity = answer(57),
    kClickRestaurant = answer(58),
    kClickStatistics = answer(59),
    kClickRivals = answer(60),
    kClickRecipes = answer(61),
    kClickPreviousRecipe = answer(62),
    kClickNextRecipe = answer(63),
    kClickRecipeList = answer(64),
    kAskRecipeName = answer(65),
    kClickNewRecipe = answer(66),               // in other pages: the button that this page marks
    kClickAddRecipe = answer(67),
    kClickLoadMenu = answer(68),
};
// To a window of the game, which may be closed. False: it is.
inline bool tell_window(const Ptr<gui::Window>& w, Answer news, uint32_t value = 0) {
    if (w) w->notify(news, gui::Note::Answer, value);
    return bool(w);
}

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
// view_branch.cpp
void on_branch_expansion_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_branch_balance_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_branch_information_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_branch_manager_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
// view_branch_furniture.cpp
void on_branch_furnishing_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_branch_decorator_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
// view_branch_staff.cpp
void on_branch_staff_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_hire_staff_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
// view_branch_menu.cpp
void on_branch_menu_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
// view_branch_advertising.cpp
void on_branch_advertising_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
// view_recipe_book.cpp
void on_recipe_book_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_automatic_recipes_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
// view_recipe_menu.cpp
void on_menu_card_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
// view_recipe_editor.cpp
void on_create_recipe_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_create_contest_recipe_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_pizza_editor_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
// view_recipe_ingredients.cpp
void on_contest_task_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_recipe_ingredients_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_contest_ingredients_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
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
// view_rival.cpp
void on_rival_annoyances_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_rival_attacks_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_rival_furnishing_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_rival_information_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_rival_manager_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_rival_staff_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_rival_menu_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_rival_contest_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_rival_screen_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
// view_crime.cpp
void on_criminal_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_assign_criminals_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_own_criminal_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_hiring_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_rival_guard_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_own_guard_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_unemployed_guard_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_rival_headquarters_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_police_station_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
// view_people.cpp
void on_official_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_mayor_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_rival_employee_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_selected_employee_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_guest_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
// view_places.cpp
void on_rival_branch_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_branch_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_public_building_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_building_site_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_stadium_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
// view_warehouse.cpp
void on_rival_warehouse_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_stock_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_warehouse_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_warehouse_expansion_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_deliveries_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_supplier_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
// view_furniture.cpp
void on_furniture_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_oven_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_pests_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
// view_posters.cpp
void on_poster_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_rival_poster_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
} // namespace pc2::sim
