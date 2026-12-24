#pragma once
#include "sim/person.h"

namespace pc2::sim {
struct Order;

// A guest at his table: chooses and buys a pizza. Percent of a normal pizza that he gets, 0 when there is none.
int order_pizza(Person&, Building&);
int rate_pizza(Person&, Building&, Order&, bool by_quality);    // 0..100
void rate_restaurant(Person&, Restaurant&, int rating);         // changes his opinion of the company
Tile* clear_plate(Person&);                                     // in front of him; the table, or nullptr
void guest_waits(Person&, int phase);                           // counts down his patience
void disgust_guests(Person& by, Restaurant&);
void hand_back_orders(Person& waiter, Restaurant&);             // to the kitchen
void guest_outside(Person&, int time_zone);                     // hunger, search, calls for a courier
} // namespace pc2::sim
