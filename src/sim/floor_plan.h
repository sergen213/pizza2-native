#pragma once
#include <cstdint>
#include "sim/object.h"

namespace pc2::sim {
struct FurnitureType;
// Four by four times coarser: what the inside of a restaurant is used for, one cell for a quarter of a chair.
struct FloorPlan {
    static constexpr int kSide = 80, kCells = kSide * kSide;
    enum Use : int16_t { Free = 0, ChairUse = 1, TableUse = 2, Wall = 9 };   // -3..-1: not part of the room
    struct Cell {
        Ptr<FurnitureType> furniture;                                       // that stands there
        int16_t use, padding;
    } cells[kCells];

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
