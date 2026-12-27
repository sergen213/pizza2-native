#pragma once
// Pages of the town, the headquarters, the options, the statistics and the glossary: fill_...() puts the present state of the game into a
// window that was just opened, or again when something has changed.
#include <cstdint>

namespace pc2::sim {
enum class BuildingPicture : int32_t { Large = 1, Small = 2 };
struct Building;
struct Company;
struct Game;
class Reader;
class Writer;
namespace gui { struct Window; }
// Options: view_game_options.cpp, view_saves.h
void fill_sound_options(gui::Window&);
void open_options_screen(gui::Window&);
void end_options_screen();
// Headquarters: view_headquarters.cpp, view_crime.cpp
void show_hired_criminals(gui::Window&);
void fill_extension(gui::Window&);
void fill_syndicate(gui::Window&);
void fill_headquarters(gui::Window&);
void fill_guards(gui::Window&);
// Town: view_town.cpp
void open_town_screen(gui::Window&);
void end_town_screen();
void show_building_page(Building&, bool gives_orders);      // what follows when the user clicks it. gives_orders: to the guards of his headquarters
void fill_town_balance(gui::Window&);
void fill_town_character(gui::Window&);
void show_talent(gui::Window&, int32_t id, int32_t value);
void show_medals(gui::Window&, int32_t canvas, int32_t count, int32_t kind);
void fill_town_information(gui::Window&);
void fill_town_aims(gui::Window&, bool tells);              // tells: the voice reads the result of the mission
void fill_town_administration(gui::Window&);
void fill_town_police(gui::Window&);
void show_police_station(gui::Window&);                     // the same, view_places.cpp
// view_town_buildings.cpp
void fill_construct_building(gui::Window&);
void show_neighbours(gui::Window&, int32_t id);             // of the shown building: guests who live there
// as small or in the size of a button. colour: number of the company, or -1. view_objects.cpp
void show_building_picture(gui::Window&, int32_t sprite, BuildingPicture, int32_t id, int32_t colour, Building&);
void fill_rent_building(gui::Window&, bool opens);
void end_rent_building();
// view_town_advertising.cpp
void fill_town_advertising(gui::Window&);
void sort_ingredients(int32_t* sorted, int32_t* second);    // by name; second: numbers from 0 on, as the original leaves it
int32_t advertised_ingredient(int32_t position);            // of the list, 0: none
// Statistics: view_statistics.cpp
void open_statistics_screen(gui::Window&);
void end_statistics_screen();
void fill_balance(gui::Window&);
void save_balance(Writer&);                                 // what the page shows; the same for the next ones
void load_balance(Reader&);
// view_statistics_branches.cpp
void fill_branches(gui::Window&, bool opens);
void end_branches();
void save_branches(Writer&);
void load_branches(Reader&);
// view_statistics_companies.cpp
void fill_companies(gui::Window&);
void end_companies();
// view_statistics_staff.cpp
void fill_staff_statistics(gui::Window&);
void end_staff_statistics();
void save_staff_statistics(Writer&);
void load_staff_statistics(Reader&);
void show_employee(gui::Window&, Company&, int32_t restaurant, bool in_statistics, int32_t position); // also on the page of a restaurant
void show_shifts(gui::Window&, int32_t first, Company&, int32_t restaurant, int32_t marked);
// view_statistics_recipes.cpp
void fill_recipe_statistics(gui::Window&, bool opens);
void end_recipe_statistics();
void save_recipe_statistics(Writer&);
void load_recipe_statistics(Reader&);
// view_rival_annoyances.cpp
void fill_rival_annoyances(gui::Window&);
// Glossary: view_glossary.cpp
void fill_glossary_buildings(gui::Window&);
void fill_glossary_houses(gui::Window&);
void fill_glossary_icons(gui::Window&);
void fill_glossary_persons(gui::Window&);
} // namespace pc2::sim
