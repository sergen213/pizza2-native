#pragma once
#include "sim/list.h"

namespace pc2::sim {
struct Ingredient : Object {
    double& price() { return field<double>(0xc0); }         // of 1000 grams
};
struct Recipe : Object {
    static constexpr uint32_t kBytes = 0x330;
    int32_t* amounts() { return &field<int32_t>(0x64); }    // by ingredient, grams
    uint8_t& on_menu() { return field<uint8_t>(0x1dc); }
    int32_t& target_group() { return field<int32_t>(0x308); }
    int32_t& recently_sold() { return field<int32_t>(0x30c); }
};
} // namespace pc2::sim
