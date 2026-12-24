#pragma once
#include "sim/list.h"
#include "sim/object.h"

namespace pc2::sim {
enum class FurnitureKind : uint8_t { None = 0, Chair = 1, Table = 2, Extra = 3, Fourth = 4, Oven = 5, IngredientBox = 7, Litter = 11 };
constexpr int kStyles = 4, kNoStyle = 4;            // furniture styles 0..3

struct FurnitureType : Object {
    enum Group : uint8_t { Decoration = 3, Heater = 6 };
    int32_t& kind() { return field<int32_t>(0x08); }
    int32_t& group() { return field<int32_t>(0x0c); }
    int32_t& style() { return field<int32_t>(0x10); }
    uint8_t& grade() { return field<uint8_t>(0x14); }
    double& oven_size() { return field<double>(0x70); }
    int16_t* tiles(int variant) { return &field<int16_t>(size_t(0x78 + variant * 12)); } // [6]: the map tile for every direction it can face
    int direction_of(int tile, int variant);        // -1 when no direction has this tile
};

// One piece in a restaurant.
struct Furniture : Object {
    static constexpr uint32_t kBytes = 0x24;
    static constexpr int kNew = 100;
    int32_t& type() { return field<int32_t>(0x04); }        // in Game::furniture_types
    int32_t& variant() { return field<int32_t>(0x08); }
    int32_t& condition() { return field<int32_t>(0x0c); }   // 0..100
    int32_t& taken_by() { return field<int32_t>(0x10); }    // id of a person, or 0
    int32_t& column() { return field<int32_t>(0x18); }
    int32_t& row() { return field<int32_t>(0x1c); }
    int32_t& tile() { return field<int32_t>(0x20); }        // index in the map
};
} // namespace pc2::sim
