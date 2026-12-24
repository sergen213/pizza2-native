#pragma once
#include "sim/object.h"

namespace pc2::sim {
struct Recipe : Object {
    static constexpr int kIngredients = 86;
    int32_t& amount(int ingredient) { return field<int32_t>(0x64 + size_t(ingredient) * 4); }
};
struct Ingredient : Object {
    uint8_t& kind() { return field<uint8_t>(0xa8); }
};
} // namespace pc2::sim
