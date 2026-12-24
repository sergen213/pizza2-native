#pragma once
#include "sim/list.h"
#include "sim/object.h"

namespace pc2::sim {
// A point where people can stand.
struct MapNode : Object {
    static constexpr uint32_t kBytes = 0x28;
    int32_t& x() { return field<int32_t>(0x0c); }
    int32_t& y() { return field<int32_t>(0x10); }
};

// A city or the inside of a restaurant, made of tiles.
struct Map : Object {
    static constexpr uint32_t kBytes = 0x10178;
    struct Contents : Object {      // what stands on a tile
        int32_t& index() { return field<int32_t>(0x00); }
        int32_t& graphic() { return field<int32_t>(0x10); }
        int32_t& signs() { return field<int32_t>(0x1c); }   // -1: none
        int16_t& node() { return field<int16_t>(0x24); }    // for walking, -1: none
    };
    struct Tile { int32_t x, y; Ptr<Contents> contents; };  // x and y on the whole picture
    int32_t& columns() { return field<int32_t>(0x1c); }
    int32_t& rows() { return field<int32_t>(0x20); }
    Tile& tile(int i) { return field<Ptr<Tile>>(0x4c)[i]; }
    Tile* tile_at(int column, int row) { return row >= 0 && row < rows() && column >= 0 && column < columns() ? &tile(columns() * row + column) : nullptr; }
    MapNode* node(int i) { return i == -1 ? nullptr : from_address<MapNode>(field<uint32_t>(0x9c) + uint32_t(i) * MapNode::kBytes); }
    int32_t& changed() { return field<int32_t>(0xf4); }     // has to be drawn again
    int32_t& offset_x() { return field<int32_t>(0xf8); }    // of people against the picture
    int32_t& offset_y() { return field<int32_t>(0xfc); }
};
static_assert(sizeof(Map::Tile) == 12);

// Four by four times coarser: what the inside of a restaurant is used for, one cell for a quarter of a chair.
struct FloorPlan {
    static constexpr int kSide = 80, kCells = kSide * kSide;
    enum Use : int16_t { Free = 0, ChairUse = 1, TableUse = 2, Wall = 9 };   // -3..-1: not part of the room
    struct Cell { int32_t unknown; int16_t use, unknown2; } cells[kCells];

    int use(int row, int column) const { return use(row * kSide + column); }
    // Cells beyond the plan count as wall; the original reads whatever lies there. No chair stands that close to the edge.
    int use(int cell) const { return cell < 0 || cell >= kCells ? int(Wall) : cells[cell].use; }
    static bool in_room(int use) { return use < -3 || (use >= 0 && use != Wall); }
    bool chair_at(int row, int column) const {      // its top left cell
        return use(row, column) == ChairUse && use(row, column + 1) == ChairUse && use(row + 1, column) == ChairUse && use(row + 1, column + 1) == ChairUse;
    }
};
static_assert(sizeof(FloorPlan) == 0xc800);
} // namespace pc2::sim
