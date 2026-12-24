#pragma once
#include "sim/object.h"

namespace pc2::sim {
struct Recipe : Object {
    static constexpr uint32_t kBytes = 0x330;
    static constexpr int kIngredients = 86, kGuestGroups = 8;
    char* name() { return &field<char>(0x04); }
    int32_t* pieces() { return &field<int32_t>(0x64); }                 // by ingredient; index 0 is never looked at
    int32_t* flavours() { return &field<int32_t>(0x1c0); }              // points, by Flavour - 1
    uint8_t& on_menu() { return field<uint8_t>(0x1dc); }
    int32_t& made_for() { return field<int32_t>(0x308); }               // guest group
    int32_t& recently_sold() { return field<int32_t>(0x30c); }
};
} // namespace pc2::sim
