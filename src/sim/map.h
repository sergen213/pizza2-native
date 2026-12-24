#pragma once
#include "sim/object.h"

namespace pc2::sim {
struct Building;
struct Point { int32_t x = 0, y = 0; };
struct Box { int32_t left, top, width, height; };
// A point where figures can turn.
struct Node {
    uint8_t unknown_00[0x0c];
    int32_t x, y;                                                   // on the map
    uint8_t unknown_14[0x14];
};
static_assert(sizeof(Node) == 0x28);

// One of the animations of the picture on a cell, such as a shop sign.
struct SpriteAnimation : Object {
    static constexpr uint8_t kStartedByRules = 2;
    uint8_t& start() { return field<uint8_t>(0x00); }
    const char* name() { return &field<char>(0x04); }
    Ptr<Object>& set() { return field<Ptr<Object>>(0x48); }
};
struct CellAnimation {
    int32_t animation;                                              // place in the animation set
    int32_t runs;
    Ptr<SpriteAnimation> kind;
};
static_assert(sizeof(CellAnimation) == 0xc);
struct CellState : Object {
    int32_t& animation_count() { return field<int32_t>(0x14); }     // of the object on the cell
    Ptr<CellAnimation>& animations() { return field<Ptr<CellAnimation>>(0x18); }
};
struct Cell { int32_t x, y; Ptr<CellState> state; };
static_assert(sizeof(Cell) == 0xc);

struct Map : Object {
    int32_t& view_min_x() { return field<int32_t>(0x2c); }
    int32_t& view_min_y() { return field<int32_t>(0x30); }
    int32_t& view_max_x() { return field<int32_t>(0x34); }
    int32_t& view_max_y() { return field<int32_t>(0x38); }
    Ptr<Cell>& cells() { return field<Ptr<Cell>>(0x4c); }
    Ptr<Node>& footpaths() { return field<Ptr<Node>>(0x9c); }
    int32_t& changed() { return field<int32_t>(0xf4); }             // has to be drawn again

    Node* footpath_node(int32_t index) { return index == -1 ? nullptr : &footpaths()[index]; }
};
} // namespace pc2::sim
