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
};

// view_dialogs.cpp
void on_help_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_message_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
// view_options.cpp
void on_sound_options_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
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
