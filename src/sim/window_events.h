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
    kHelpWasRead = answer(79),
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
    kSloganChosen = answer(15),
    kAdvertisedIngredientChosen = answer(16),
    kComparedRivalChosen = answer(17),
    kDeleteRecipe = answer(30),
    kRecipeTakenOff = answer(31),               // chosen from the menu
    kSaveRecipe = answer(32),
    kRecipeFileChosen = answer(33),
    kRecipeLoaded = answer(34),
    kRecipeNamed = answer(35),                  // value: the name
    kInventRecipe = answer(36),
    kRecipeChosen = answer(38),
    kMenuFileChosen = answer(39),
    kLoadMenu = answer(40),
    kSaveMenu = answer(41),
    kTakeOffMenu = answer(42),
    kMenuNamed = answer(43),                    // value: the name
    kDeleteUsedRecipe = answer(44),
    kKeepUsedRecipe = answer(45),
    kEditedRecipeChosen = answer(46),
    kHiringRestaurantChosen = answer(81),
    kDismissEmployee = answer(90),
    kLayFloor = answer(145),
    kChangeRoomStyle = answer(146),
    // News that windows and the game tell them
    kStaffHasChanged = answer(13),
    kRestaurantsHaveChanged = answer(23),
    kShowRecipe = answer(47),                   // value: its position among those of the company, below 0: the one that is shown already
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
    kRestaurantChosen = answer(82),             // value: its id
    kMoneyHasChanged = answer(88),
    kDayHasPassed = answer(100),
    kHourHasPassed = answer(101),
    kSelectRecipe = answer(102),                // value: the recipe
    kGuestsHaveChanged = answer(103),
    kTabsHaveChanged = answer(137),
    kContestIsOver = answer(147),
    kRestaurantCloses = answer(154),            // for rebuilding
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

// view_dialogs.cpp
void on_help_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_message_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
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
} // namespace pc2::sim
