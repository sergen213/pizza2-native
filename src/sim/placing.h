#pragma once
// Putting a piece of furniture into a restaurant: where it can stand, and how it is turned.
#include <cstdint>

namespace pc2::sim {
struct Furniture;
struct Game;
struct List;
struct Restaurant;

// Whether the chosen type can stand there. The place is in the view, or a cell; then mouse is where the pointer is, or -1, -1.
struct PlaceToStand { int32_t x, y; bool is_cell; int32_t mouse_x = -1, mouse_y = -1; };
bool can_stand(Game&, PlaceToStand, bool checks_people);
bool is_in_the_way(Game&, const List& cells);           // of somebody who stands or goes there now
bool blocks_people(Game&, const List& cells);           // somebody could not reach a place any more
void turn_placed(Game&);                                // to the next side
bool press_while_furnishing(Game&, int32_t note);       // the right button; false: not on the page for it
bool take_away(Game&, Restaurant&, Furniture&);
bool is_in_use(Restaurant&, Furniture&);                // a chair, or one of those around a table
} // namespace pc2::sim
