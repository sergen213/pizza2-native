#pragma once
#include "sim/object.h"

namespace pc2::sim {
struct CellAnimation;
struct Layer {
    int32_t sprite;                                 // index in the library; -1 = nothing, -2 = nothing, but taken by furniture beside it
    int32_t animation_count;
    Ptr<CellAnimation> animations;
};
constexpr int32_t kNoSprite = -1;

struct CellState {
    int32_t number;                                 // row * columns + column
    Layer ground, object;
};
struct Cell {
    int32_t x, y;                                   // of the upper left corner on the map
    Ptr<CellState> state;                           // null outside of the visible part
};
static_assert(sizeof(Cell) == 0xc);

// A city or a room of a restaurant.
struct Map : Object {
    int32_t& stock_column() { return field<int32_t>(0x100); }       // corners of a room, with some distance
    int32_t& stock_row() { return field<int32_t>(0x104); }
    int32_t& guests_end_column() { return field<int32_t>(0x108); }
    int32_t& kitchen_end_row() { return field<int32_t>(0x10c); }
};
} // namespace pc2::sim
