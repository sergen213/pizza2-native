#pragma once
#include "sim/list.h"

namespace pc2::sim {
struct Player;
struct FurnitureType : Object {
    static constexpr uint32_t kBytes = 0xe8, kRecord = 0x08;            // where the copy of a record of the table begins
    static constexpr int kDirections = 8, kSpritesPerDirection = 6, kSprites = 2500;
    static constexpr int32_t kEnd = 12;                                 // category of the record behind the last one
    int32_t& category() { return field<int32_t>(0x08); }                // 1..6 have a price
    char* name() { return &field<char>(0x18); }
    int32_t& width() { return field<int32_t>(0x68); }                   // in places
    int32_t& height() { return field<int32_t>(0x6c); }
    double& price_factor() { return field<double>(0x70); }
    int16_t* sprites(int32_t direction) { return &field<int16_t>(0x78 + size_t(direction) * kSpritesPerDirection * 2); }    // -1: no more

    double price(Player*);                                              // whole money
    void get_size(int32_t& wide, int32_t& high) { wide = width(); high = height(); }
    int32_t directions();
    int32_t sprites_of(int32_t direction);
    int32_t position_of_sprite(int32_t sprite, int32_t direction);      // -1: not there
};
FurnitureType* furniture_type_of(int32_t sprite);                       // nullptr: no furniture
void create_furniture_types(List& to);                                  // all, when the game begins
} // namespace pc2::sim
