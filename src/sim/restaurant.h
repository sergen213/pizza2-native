#pragma once
#include "sim/list.h"

namespace pc2::sim {
struct Building;
struct Recipe;
struct Restaurant : Object {
    static constexpr uint32_t kBytes = 0x1a3c;
    char* name() { return &field<char>(0x04); }                         // 32 characters
    int32_t& company() { return field<int32_t>(0x30); }                 // number
    int32_t& size_class() { return field<int32_t>(0x34); }
    int32_t& extensions() { return field<int32_t>(0x38); }
    int32_t& id() { return field<int32_t>(0x3c); }
    int32_t& manager() { return field<int32_t>(0x14c4); }               // staff member or 0
    Ptr<Recipe>& special_recipe() { return field<Ptr<Recipe>>(0x14dc); } // sold here only, besides the menu
    List& workers() { return field<List>(0x1500); }
    Ptr<Building>& building() { return field<Ptr<Building>>(0x16f0); }
    uint8_t& is_built() { return field<uint8_t>(0x16f4); }              // built, not leased
};
} // namespace pc2::sim
