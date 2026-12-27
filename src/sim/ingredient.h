#pragma once
// An ingredient of pizzas.
#include "sim/object.h"

namespace pc2::sim {
struct Game;
constexpr int32_t kCuts = 4, kDirections = 8;           // from the whole piece to the smallest; the eight ways a piece can lie
namespace kind { enum : uint8_t { None, Vegetable, Cheese, Meat, Fish, Fruit, Spice, Count }; }
constexpr int32_t kIngredientKinds = kind::Count;

struct Ingredient : Object {
    static constexpr uint32_t kBytes = 0xd8;
    int16_t& width(int32_t cut, int32_t direction) { return field<int16_t>(0x08 + size_t(cut * kDirections + direction) * 2); }
    int16_t& height(int32_t cut, int32_t direction) { return field<int16_t>(0x48 + size_t(cut * kDirections + direction) * 2); }
    char* recipe_name() { return &field<char>(0x88); }
    uint8_t& kind() { return field<uint8_t>(0xa8); }
    int32_t& weight(int32_t cut) { return field<int32_t>(0xac + size_t(cut) * 4); }  // of one piece, in grams
    double& price() { return field<double>(0xc0); }                                 // per kilogram
    int8_t& look(int32_t cut) { return field<int8_t>(0xc8 + size_t(cut)); }          // negative: unsuitable cut
    int8_t& refinement() { return field<int8_t>(0xcc); }
    int8_t& thrill() { return field<int8_t>(0xcd); }
    int32_t& number() { return field<int32_t>(0xd0); }                              // from 1

    uint8_t best_cut();
    uint8_t any_cut();                                                              // a random one that suits, never the whole piece
};
void create_ingredients(Game&);                                                     // all, when the game begins
} // namespace pc2::sim
