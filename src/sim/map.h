#pragma once
#include "sim/object.h"

namespace pc2::sim {
struct Point { int32_t x = 0, y = 0; };

// What stands on a tile and how one can use it.
struct TileInfo : Object {
    int32_t& index() { return field<int32_t>(0x00); }           // of the tile, row by row
    int32_t& ground() { return field<int32_t>(0x04); }
    int32_t& object() { return field<int32_t>(0x10); }          // what stands here
    int16_t& node() { return field<int16_t>(0x24); }            // -1: nobody walks here
    int32_t& walkable() { return field<int32_t>(0x28); }
    bool in_dining_room() { return ground() == 0x34e || ground() == 0x350; }
    uint8_t& picture(int i) { return field<uint8_t>(0x2c + size_t(i)); } // for a table: the plate on each of its sides
};
struct Tile {
    int32_t x, y;
    Ptr<TileInfo> info;
};
static_assert(sizeof(Tile) == 12);

// A place in the network of ways.
struct Node : Object {
    static constexpr size_t kBytes = 0x28;
    int32_t& tile() { return field<int32_t>(0x08); }
    int32_t& x() { return field<int32_t>(0x0c); }
    int32_t& y() { return field<int32_t>(0x10); }
    static constexpr int kNeighbours = 8;
    int16_t& neighbour(int i) { return field<int16_t>(0x14 + size_t(i) * 2); } // -1: none
};

// A city or the inside of a restaurant.
struct Map : Object {
    int32_t& width() { return field<int32_t>(0x1c); }           // in tiles
    int32_t& height() { return field<int32_t>(0x20); }
    int32_t& scroll_x() { return field<int32_t>(0x24); }
    int32_t& scroll_y() { return field<int32_t>(0x28); }
    Ptr<Tile>& tiles() { return field<Ptr<Tile>>(0x4c); }
    Ptr<Node>& nodes() { return field<Ptr<Node>>(0x9c); }
    int32_t& origin_x() { return field<int32_t>(0xf8); }        // from figures' positions to positions on the map
    int32_t& origin_y() { return field<int32_t>(0xfc); }

    Tile* tile(int32_t index) { return &tiles()[index]; }
    Node* node(int32_t index) { return index == -1 ? nullptr : from_address<Node>(address_of(nodes().get()) + uint32_t(index) * uint32_t(Node::kBytes)); }
    Node* node_of(int32_t tile_index) { return node(tile(tile_index)->info->node()); }
};
} // namespace pc2::sim
