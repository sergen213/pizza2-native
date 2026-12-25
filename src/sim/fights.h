#pragma once
#include "sim/person.h"

namespace pc2::sim {
struct Restaurant;

// A place two tiles beside somebody. direction: from there back to him; unchanged when there is no place.
Node* place_beside(Person&, int32_t other, int32_t& direction);

// Guards and policemen: looks around, begins or continues a pursuit. True while he follows somebody.
bool watch(Person&, Restaurant&);
bool meet_guards(Person& gangster, Restaurant&);                // true: a fight begins
void fight(Person&, Restaurant&);                               // one step inside a restaurant
void fight_outside(Person&);                                    // one step in front of a warehouse
bool is_in_reach(Person&, int32_t victim);
int32_t strike_motion(Person&, Person& victim);                 // with its sound
void lead_away_prisoners(Person& policeman);

bool abduct(Person& gangster, Restaurant&);                     // true: the employee was near and comes along
bool is_being_abducted(Person& employee);                       // or was, by a gangster who still lives in the city
bool abduction_is_pointless(Person& gangster, Restaurant&);     // the employee does not work here any more
} // namespace pc2::sim
