#pragma once
// The windows that every part of the game uses: pages, and dialogs that lie over them. Texts are copied.
#include <cstdint>

namespace pc2::sim {
struct Company;
struct Game;
struct List;
struct Person;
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
// A line of text. characters: gui::Input::Allowed; 0: it can only be read.
void ask_for_text(Game&, bool first_field, int32_t yes, const char* title, const char* text, const char* value, int32_t no, gui::Window* owner, int32_t characters);
void open_letter(Game&, int32_t kind, int32_t button);  // the user clicked it
void show_offer(Game&, int32_t letter);                 // of a mission, in a letter
void show_tutorial(Game&, bool opens);                  // the current step
void close_tutorial(Game&);
void show_or_hide_tutorial(Game&, int32_t shown);

// ---- pages (view_pages.cpp)
void close_page(Game&);
uint32_t open_restaurant_page(Game&);                   // the one of the current view; both return the number of the window
uint32_t open_town_page(Game&, bool marks_tab);
void change_view(Game&, int32_t view, int32_t option);  // later, by the main loop
void show_person(Game&, Person&);                       // where he is, with the page about him
void show_own_restaurant(Game&);                        // the first one, unless one of them is shown already
void stop_placing(Game&, bool tells_page);              // of furniture

// ---- parts of several windows (view_parts.cpp)
void show_stars(gui::Window&);                          // of the shown restaurant
void show_logo(gui::Window&, int32_t id, Company*);     // null: hides it
void show_mood(gui::Window&, int32_t first_id, int32_t guest_group, int32_t percent, const char* title); // group -1: all; without a title there is no hint
} // namespace pc2::sim
