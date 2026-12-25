#pragma once
#include "sim/person.h"

namespace pc2::sim {
// One step of everybody, five times a second in a restaurant and once a second in the street.
void step_inside(Person&);
void step_guest_outside(Person&, int time_zone);                // people with a plan for the day
void step_outside(Person&);                                     // all others
} // namespace pc2::sim
