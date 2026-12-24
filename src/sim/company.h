#pragma once
#include "sim/list.h"
#include "sim/restaurant.h"
#include "sim/warehouse.h"

namespace pc2::sim {
struct Building;
struct Recipe;
struct Company : Object {
    static constexpr int kMostHeadquartersLevel = 3;
    char* name() { return &field<char>(0x08); }
    int32_t& number() { return field<int32_t>(0x48); }
    int32_t& player_number() { return field<int32_t>(0x4c); }
    int32_t& contest_entry() { return field<int32_t>(0x50); }       // -1: takes no part in the baking contest
    int32_t& contests_won() { return field<int32_t>(0x54); }
    int32_t& headquarters_level_since() { return field<int32_t>(0x60); } // day
    int32_t& reputation() { return field<int32_t>(0xf0); }          // percent
    List& recipes() { return field<List>(0x110); }
    List& advertising() { return field<List>(0x12c); }
    List& restaurants() { return field<List>(0x148); }
    List& warehouses() { return field<List>(0x180); }
    Ptr<Recipe>& contest_recipe() { return field<Ptr<Recipe>>(0x1d4); }
    Ptr<Building>& headquarters() { return field<Ptr<Building>>(0x1d8); }
    uint32_t& colour() { return field<uint32_t>(0x1dc); }
    int32_t& logo() { return field<int32_t>(0x1e0); }
};
} // namespace pc2::sim
