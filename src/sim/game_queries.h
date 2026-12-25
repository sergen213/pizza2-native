#pragma once
// Questions about the running game that its windows, the computer players and the rules ask.
#include <cstdint>
#include "sim/person.h"

namespace pc2::sim {
struct Building;
struct Company;
struct Game;
struct Restaurant;
struct FurnitureType;

FurnitureType* find_furniture_type(Game&, int32_t kind, int32_t style, uint32_t grade, int32_t* position); // position may be null
Restaurant* restaurant_of(Game&, int32_t company, int32_t id);
constexpr int32_t kAnyCompany = -1;
int32_t count_at_work(Game&, Job, Role, Building*, int32_t employer);       // inside a building; null: in any
int32_t count_on_the_way(Game&, Job, Role, Building* to, int32_t employer);
Person* find_person(Game&, Role, bool only_free);        // free: unemployed, on the map and not in a building
int32_t company_of_player(Game&, int32_t player);        // number, or -1
int32_t count_unemployed(Game&, Role);
Person* find_unemployed(Game&, Role);
int32_t satisfaction(Game&, int32_t guest_group, int32_t quality);     // with a recipe or with fresh goods, percent
bool may_be_attacked(Game&, Building*, Person* guard);  // his employer, or the owner of the building: neither side pays the other for protection
int32_t restaurant_before(Game&, int32_t id, bool largest_too);             // of the user, by number, for the arrows of a page; 0: none
int32_t restaurant_after(Game&, int32_t id, bool largest_too);
} // namespace pc2::sim
