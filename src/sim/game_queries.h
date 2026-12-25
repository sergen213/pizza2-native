#pragma once
// Questions about the running game that its windows, the computer players and the rules ask.
#include <cstdint>
#include "sim/person.h"

namespace pc2::sim {
struct Building;
struct City;
struct Company;
struct Game;
struct List;
struct Restaurant;
struct Score;
struct Stock;
struct Warehouse;
struct FurnitureType;

FurnitureType* find_furniture_type(Game&, int32_t kind, int32_t style, uint32_t grade, int32_t* position); // position may be null
Restaurant* restaurant_of(Game&, int32_t company, int32_t id);
Warehouse* warehouse_of(Game&, int32_t company, int32_t id);
List* list_rival_restaurants(Game&);                    // the caller deletes the list
int32_t count_restaurants(Game&, int32_t city);
int32_t direction_of(Game&, int32_t sprite, int32_t furniture_type, int32_t variant); // of a piece of furniture, -1: unknown
void get_end_sprites(Game&, int32_t furniture_type, int32_t variant, int32_t& first, int32_t& last);
constexpr int32_t kAnyCompany = -1;
int32_t count_at_work(Game&, Job, Role, Building*, int32_t employer);       // inside a building; null: in any
int32_t count_on_the_way(Game&, Job, Role, Building* to, int32_t employer);
Person* find_official(Game&, int32_t office);           // who is free
Person* applicant_before(Game&, Person&);               // of the same role, in a circle
Person* applicant_after(Game&, Person&);
Person* find_person(Game&, Role, bool only_free);        // free: unemployed, on the map and not in a building
int32_t company_of_player(Game&, int32_t player);        // number, or -1
int32_t count_unemployed(Game&, Role);
Person* find_unemployed(Game&, Role);
int32_t satisfaction(Game&, int32_t guest_group, int32_t quality);     // with a recipe or with fresh goods, percent
double accepted_price(City&, int32_t kind);             // by guests with the income of this city. kind: of what is sold
double floor_price(int32_t floor);                      // of a room, by number of the floor, 0 to 3; others are free
double wall_price(int32_t walls);
double empty_stock(Game&, Stock&, Company&);            // returns what it was worth, with the ingredients of the menu
int32_t share_of_sales(Game&, int32_t company);         // percent
bool has_rival_in_contest(Game&);
void count_best_scores(Game&, Ptr<Score> (&best)[6]);   // company_best.cpp. New objects, for every company that there is
int32_t start_money(int32_t difficulty);
// Where the user has criminals: they can attack. The buildings of a company are numbered: restaurants, from 20 its warehouses, 40 the headquarters.
int32_t count_attack_targets(Game&, int32_t& first_place, int32_t& first_company);
bool is_attack_target(Game&, int32_t place, int32_t company);
const char* role_name(Role);
uint32_t line_colour(int32_t number);                   // of a curve in the statistics, 0 to 20
bool may_be_attacked(Game&, Building*, Person* guard);  // his employer, or the owner of the building: neither side pays the other for protection
int32_t restaurant_before(Game&, int32_t id, bool largest_too);             // of the user, by number, for the arrows of a page; 0: none
int32_t restaurant_after(Game&, int32_t id, bool largest_too);
} // namespace pc2::sim
