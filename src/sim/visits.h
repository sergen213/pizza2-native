#pragma once
// What people do on their way to a house and when they are there.
#include "sim/person.h"

namespace pc2::sim {
struct Restaurant;

void change_role(Person&);                                      // in the street; takes next_role()
void do_errand(Person&, Errand);                                // on arrival
void arrive_at_stadium(Person&);

void go_to_stadium(Person&);
void invite_to_stadium(Person&);
void end_of_match(Person&);

void send_official(Person&, Restaurant&, int office, int bribed_by, bool bribed);
void send_courier(Person&, Restaurant&, Job);
void send_bomber(Person&, Building&, Job);                      // BlowUpHeadquarters or BlowUpWarehouse
void send_to_restaurant(Person&, Restaurant&, Job);
void send_armed(Person&, Restaurant&, Job);

enum class StaffProblem : uint8_t { None = 0, Exhausted = 1, InTraining = 2, InTreatment = 3, Unmotivated = 4, DeliversPizza = 7 };
StaffProblem staff_problem(Person&);                            // of the player's own employees
bool can_be_deleted(Person&);                                  // takes the dead off the lists of buildings
} // namespace pc2::sim
