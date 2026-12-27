#pragma once
// The windows that every part of the game uses: pages, and dialogs that lie over them. Texts are copied.
#include <cstdint>
#include <span>

namespace pc2::sim {
struct Building;
struct Company;
struct Furniture;
struct Game;
struct List;
struct Person;
enum class Window : uint8_t;
namespace gui { struct Window; }

// ---- dialogs (view_dialogs.cpp). There is only one at a time: while one is open, the others do nothing. The answer goes to the owner as
// Note::Answer; without an owner to the page.
constexpr int32_t kNoAnswer = -1;
void close_dialog(Game&);
gui::Window* dialog_owner(Game&);                       // of the open one
void show_message(Game&, int32_t answer, const char* title, const char* text, gui::Window* owner);
// letter: what it is about, or -1. state: of Game::question_state().
void ask(Game&, int32_t yes, const char* title, const char* text, int32_t no, gui::Window* owner, int32_t letter, bool state);
void show_help(Game&, int32_t answer, const char* file, const char* title, gui::Window* owner);
void choose_from_list(Game&, int32_t answer, const char* title, const char* subtitle, List* lines, int32_t marked, gui::Window* owner); // of ListEntry
void show_lines(Game&, int32_t first);                  // of that list
void choose_town(Game&, int32_t answer, const char* title, const char* text, List* towns, int32_t marked, gui::Window* owner);
void show_towns(Game&, int32_t first);
void set_dialog_position(Game&, int32_t);
void keep_chosen_line(Game&);                           // its value stays in Game::dialog_value() when the list goes
void show_player_status(Game&);                         // of the computer players, a tool of the authors
// A line of text. characters: gui::Input::Allowed; 0: it can only be read.
void ask_for_text(Game&, bool first_field, int32_t yes, const char* title, const char* text, const char* value, int32_t no, gui::Window* owner,
    int32_t characters);
void open_letter(Game&, int32_t kind, int32_t button);  // the user clicked it
void show_offer(Game&, int32_t letter);                 // of a mission, in a letter
void show_tutorial(Game&, bool opens);                  // the current step
void close_tutorial(Game&);
void tutorial_to_front(Game&);
void show_or_hide_tutorial(Game&, int32_t shown);

void show_failure(Game&, const char* text, const char* title);   // of a mission; the game pauses
void show_failure_in_menu(const char* text, const char* title);

// ---- looking for a name (view_search.cpp)
void ask_for_person(Game&);
void search_person(Game&, char* part_of_name);          // turns it into capital letters
void show_chosen_person(Game&);                         // from the list of those who were found
void show_person_or_his_place(Game&, Person&);          // the jail for free criminals, the building of a supplier, or why there is no page
void choose_place(Game&);
void become_company(Game&, int32_t company);            // -1: the one that was chosen in the dialog. A tool of the authors

// ---- pages (view_pages.cpp)
constexpr int32_t kAdministrationView = 3;              // Game::OfficeView, for a test
constexpr int32_t kAdministrationPage = 12;             // its page about the building itself
constexpr int32_t kSubjectPage = 10;                    // in the views of the town and of a restaurant: about what was clicked
void close_page(Game&);
void close_tabs(Game&);
void close_main_window(Game&);
void change_to_next_view(Game&);                        // when change_view() has asked for one; view_changes.cpp
void close_all_windows(Game&, int32_t before_view);     // nothing when this is the current view
// The page of the current view that its page_number() says. All return the number of the window, which is not shown yet.
uint32_t open_restaurant_page(Game&);
uint32_t open_town_page(Game&, bool marks_tab);
uint32_t open_rival_page(Game&);
uint32_t open_headquarters_page(Game&);
Window headquarters_page(Game&);                        // that this would open
uint32_t open_administration_page(Game&);
uint32_t open_recipe_page(Game&);
uint32_t open_statistics_page(Game&);
uint32_t open_options_page(Game&);
// What the user can click on the map or in a restaurant. Each has a page of its own.
enum class Subject : int32_t {
    Crime = 1, Criminal, Warehouse, RivalWarehouse, RivalHeadquarters, Mayor, Jail, FreePoster, Stadium, Supplier, Furniture, UnemployedGuard, RivalGuard,
    Applicant, Guest, Official, OwnCriminal, PublicBuilding, Guard, BuildingSite, RivalRestaurant, Stock, RivalEmployee, Vermin, RentedPoster, Restaurant,
    PoliceStation = 28, Employee, WarehouseDeliveries, WarehouseExpansion, Oven
};
void show_time(Game&, gui::Window*);                    // in the bar of a window; null: of the main window
uint32_t open_subject(Game&, Subject);
int32_t show_subject(Game&, Building*, Person*, Furniture*, bool again); // changes to the page about one of them. again: also when it is shown already
void change_view(Game&, int32_t view, int32_t option);  // later, by the main loop
void show_person(Game&, Person&);                       // where he is, with the page about him
void show_own_restaurant(Game&);                        // the first one, unless one of them is shown already
void stop_placing(Game&, bool tells_page);              // of furniture

// ---- a restaurant (view_restaurant.cpp)
void fill_restaurant_window(gui::Window&);
void leave_restaurant_window();                         // when it ends
void show_extension(gui::Window&);                      // hours and price on that page

// ---- rows of little figures that stand for guests (view_people.cpp). field: the element that they lie on
// [group][company]; all return whether the field has a picture
bool show_visits(gui::Window&, int32_t field, int32_t own_company, const int32_t (&visits)[8][8]);
constexpr int32_t kCrowdRoles = 36;
bool show_crowd(gui::Window&, int32_t field, std::span<const int32_t, kCrowdRoles> people);                 // by role
void show_visits_by_hour(gui::Window&, int32_t field, const int32_t (&visits)[8][8]);               // [time zone][group]
void show_guests(gui::Window&, int32_t field, std::span<const int32_t, 8> guests);                  // by group
void show_guests_near(gui::Window&, int32_t field, std::span<const int32_t, 8> guests);

// ---- parts of several windows (view_parts.cpp)
void show_stars(gui::Window&);                          // of the shown restaurant
void show_logo(gui::Window&, int32_t id, Company*);     // null: hides it
void show_mood(gui::Window&, int32_t first_id, int32_t guest_group, int32_t percent, const char* title); // group -1: all; without a title there is no hint
} // namespace pc2::sim
