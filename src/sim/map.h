#pragma once
#include "sim/list.h"

namespace pc2::sim {
struct Rect { int32_t left, top, right, bottom; };
struct CellAnimation;
struct Layer {
    int32_t sprite;                                 // index in the library; -1 = nothing
    int32_t animation_count;
    Ptr<CellAnimation> animations;
};
struct CellState {
    int32_t number;                                 // row * columns + column
    Layer ground, object;
    int32_t marks;                                  // bits: signs above a building; -1 = none
    uint32_t figures;
    int16_t node;
    uint16_t reserved_26;
    int32_t walkable;
    uint8_t flags[4];                               // [0]: progress of a telephone call; [2]: lights
};
struct Cell {
    int32_t x, y;                                   // of the upper left corner on the map
    Ptr<CellState> state;
};
static_assert(sizeof(Cell) == 0xc && offsetof(CellState, flags) == 0x2c);

// A point where figures can turn.
struct Node {
    uint8_t flags, reserved_01;
    uint16_t id, index;
    uint8_t kind, reserved_07;
    int32_t cell, x, y;
    int16_t links[8];
    uint8_t unknown_24, reserved_25[3];
    static constexpr uint8_t kAddress = 1, kStation = 2;
};
static_assert(sizeof(Node) == 0x28);

// A city or a room of a restaurant.
struct Map : Object {
    int32_t& cell_width() { return field<int32_t>(0x0c); }
    int32_t& cell_height() { return field<int32_t>(0x10); }
    int32_t& columns() { return field<int32_t>(0x1c); }
    int32_t& rows() { return field<int32_t>(0x20); }
    int32_t& view_x() { return field<int32_t>(0x24); }              // upper left corner of the view, on the map
    int32_t& view_y() { return field<int32_t>(0x28); }
    Ptr<Cell>& cells() { return field<Ptr<Cell>>(0x4c); }
    Ptr<Node>& footpaths() { return field<Ptr<Node>>(0x9c); }
    List& stations() { return field<List>(0x11c); }                 // nodes

    Node* footpath(int32_t node) { return node == -1 ? nullptr : &footpaths()[node]; }
};
} // namespace pc2::sim
