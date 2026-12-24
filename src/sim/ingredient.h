#pragma once
#include "sim/object.h"

namespace pc2::sim {
constexpr int kIngredientKinds = 6;                                 // Vegetable = 1, Cheese, Meat, Fish, Fruit, Spice
struct Ingredient : Object {
    uint8_t& kind() { return field<uint8_t>(0xa8); }                // 0: dough
    double& price() { return field<double>(0xc0); }                 // per kilogram
    int8_t& refinement() { return field<int8_t>(0xcc); }
    int8_t& thrill() { return field<int8_t>(0xcd); }
    int32_t& number() { return field<int32_t>(0xd0); }              // from 1
};
} // namespace pc2::sim
