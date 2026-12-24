#pragma once
#include "sim/object.h"

namespace pc2::sim {
struct FurnitureType : Object {
    enum Group : int32_t { Chair = 1, Table = 2, Plant = 3, Decoration = 4, Oven = 5, Heater = 6, Partition = 7 };
    static constexpr int32_t kAnyStyle = 4, kAnyGrade = 4;  // it fits all of them
    static constexpr int32_t kVariants = 8;
    int32_t& kind() { return field<int32_t>(0x08); }
    int32_t& group() { return field<int32_t>(0x0c); }
    int32_t& style() { return field<int32_t>(0x10); }       // 0..3
    uint8_t& grade() { return field<uint8_t>(0x14); }       // 0..2: cheap to expensive
    int32_t& width() { return field<int32_t>(0x68); }       // in cells
    int32_t& depth() { return field<int32_t>(0x6c); }
    int16_t* tiles(int32_t variant) { return &field<int16_t>(size_t(0x78 + variant * 12)); } // [6]: a sprite for every direction it can face
};
// One piece in a restaurant.
struct Furniture : Object {
    static constexpr uint32_t kBytes = 0x24;
    int32_t& column() { return field<int32_t>(0x18); }
    int32_t& row() { return field<int32_t>(0x1c); }
    int32_t& tile() { return field<int32_t>(0x20); }        // number of the cell
};
} // namespace pc2::sim
