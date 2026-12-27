#pragma once
// What the game does with many people at once.
#include <cstdint>
#include "sim/person.h"

namespace pc2::sim {
struct Building;
struct Game;
struct List;

void remove_person(Game&, Person&);                         // from the city; he keeps his number, but nothing of him is seen any more
int32_t add_person(Game&, Person&);                         // to the game; everybody but criminals and vermin begins at home. Returns the id
List* list_free_guests(Game&);                              // who has no job and is not travelling. The caller deletes the list
void replace_in_plans(Game&, Building&);                    // it goes: everybody who lives there or wants to go there gets another one
void send_visitors_away(Game&, Building&);                  // to what they plan for this time of the day
void share_guests(Game&, Building& opened);                 // it takes some places in the plans from others of its type
constexpr int32_t kTravellers = 10;                                             // the usual number of guests
void send_travelling(Game&, int32_t guests, int32_t company, int32_t change); // see the definition
void change_opinions(Game&, int32_t company, int32_t percent, int32_t guest_group);     // group -1: all
void give_up_jobs_at(Game&, Building*, bool everybody, Person* except);  // criminals; everybody: also policemen, punks, guards and couriers
void give_up_job_at(Person&, Building*, bool everybody);
int32_t count_planned_visits(Game&, Building&, int32_t (&visits)[Person::kTimeZones][kGuestGroups]);
int32_t share_of_visits(Game&, int32_t guest_group, int32_t company);   // percent; group -1: all
} // namespace pc2::sim
