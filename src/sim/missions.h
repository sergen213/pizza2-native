#pragma once
#include "sim/object.h"

namespace pc2::sim {
// Rewards and punishments that the missions left behind. Most are counters: how often it may still happen, or how strong it is.
struct Missions : Object {
    static constexpr uint32_t kBytes = 0x250;
    uint8_t& is_running() { return field<uint8_t>(0x04); }
    int32_t& kind() { return field<int32_t>(0x48); }
    int32_t& hours_left() { return field<int32_t>(0x4c); }
    int32_t& punishment() { return field<int32_t>(0x54); }                      // number of its text
    int32_t& hours_to_next() { return field<int32_t>(0x5c); }
    uint8_t& punishes() { return field<uint8_t>(0x60); }                        // when the time is over
    int32_t& message() { return field<int32_t>(0x64); }                         // id
    int32_t& free_warehouse() { return field<int32_t>(0xbc); }                  // the next one
    int32_t& free_restaurant() { return field<int32_t>(0xc0); }
    int32_t& fast_ovens() { return field<int32_t>(0xc8); }                      // the smallest so many of the eight sizes
    int32_t& better_layout() { return field<int32_t>(0xe4); }
    int32_t& better_recipes() { return field<int32_t>(0xe8); }
    int32_t& mayor_gifts() { return field<int32_t>(0xf8); }                     // while there are any the mayor prefers the player to every sponsor
    int32_t& half_rent() { return field<int32_t>(0xfc); }
    int32_t& no_rent() { return field<int32_t>(0x10c); }
    int32_t& cheap_restaurant() { return field<int32_t>(0x120); }
    int32_t& cheap_headquarters() { return field<int32_t>(0x14c); }
    int32_t& free_headquarters() { return field<int32_t>(0x15c); }
    int32_t& dear_warehouse() { return field<int32_t>(0x1a0); }
    int32_t& dear_restaurant() { return field<int32_t>(0x1a4); }
    int32_t& slow_ovens() { return field<int32_t>(0x1a8); }                     // like fast_ovens()
    int32_t& worse_layout() { return field<int32_t>(0x1c8); }
    int32_t& worse_recipes() { return field<int32_t>(0x1cc); }
    int32_t& dear_rent() { return field<int32_t>(0x1e0); }
    int32_t& dear_headquarters() { return field<int32_t>(0x230); }
};
} // namespace pc2::sim
