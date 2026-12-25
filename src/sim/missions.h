#pragma once
#include "sim/object.h"

namespace pc2::sim {
// Rewards and punishments that the missions left behind. Most are counters: how often it may still happen, or how strong it is.
struct Missions : Object {
    int32_t& offered_level() { return field<int32_t>(0x44); }                   // 0..3; this and what follows is about the mission that is offered
    int32_t& offered_reward() { return field<int32_t>(0x48); }
    int32_t& offered_hours() { return field<int32_t>(0x4c); }                   // to do it in
    int32_t& offered_punishment() { return field<int32_t>(0x50); }              // from 1
    int32_t& offered_task() { return field<int32_t>(0x58); }
    uint8_t& must_be_accepted() { return field<uint8_t>(0x60); }
    int32_t& offer_letter() { return field<int32_t>(0x64); }                    // position among the messages
    int32_t& half_price_annoyances() { return field<int32_t>(0x9c); }
    int32_t& free_thug_training() { return field<int32_t>(0xa0); }
    int32_t& free_gangster_training() { return field<int32_t>(0xa4); }
    int32_t& stronger_gangsters() { return field<int32_t>(0xa8); }
    int32_t& expected_visitors() { return field<int32_t>(0xb8); }               // Role::CelebrityGuest
    int32_t& free_warehouse() { return field<int32_t>(0xbc); }                  // the next one
    int32_t& free_restaurant() { return field<int32_t>(0xc0); }
    int32_t& larger_influence() { return field<int32_t>(0xc4); }
    int32_t& fast_ovens() { return field<int32_t>(0xc8); }                      // the smallest so many of the eight sizes
    int32_t& free_furnishing() { return field<int32_t>(0xd4); }                 // by the computer, the next one
    int32_t& free_courses() { return field<int32_t>(0xdc); }
    int32_t& free_health_resorts() { return field<int32_t>(0xe0); }
    int32_t& better_layout() { return field<int32_t>(0xe4); }
    int32_t& better_recipes() { return field<int32_t>(0xe8); }
    int32_t& free_advertising() { return field<int32_t>(0xec); }
    int32_t& mayor_gifts() { return field<int32_t>(0xf8); }                     // while there are any the mayor prefers the player to every sponsor
    int32_t& half_rent() { return field<int32_t>(0xfc); }
    int32_t& no_rent() { return field<int32_t>(0x10c); }
    int32_t& cheap_supplier() { return field<int32_t>(0x114); }                 // see supplier_of()
    int32_t& cheap_restaurant() { return field<int32_t>(0x120); }
    int32_t& free_rats() { return field<int32_t>(0x12c); }
    int32_t& free_stink_bombs() { return field<int32_t>(0x13c); }
    int32_t& free_cockroaches() { return field<int32_t>(0x140); }
    int32_t& free_attacks() { return field<int32_t>(0x148); }
    int32_t& cheap_headquarters() { return field<int32_t>(0x14c); }
    int32_t& free_extension() { return field<int32_t>(0x150); }
    int32_t& free_headquarters() { return field<int32_t>(0x15c); }
    int32_t& cheap_extension() { return field<int32_t>(0x160); }
    int32_t& healthier_guards() { return field<int32_t>(0x164); }
    int32_t& stronger_guards() { return field<int32_t>(0x168); }
    int32_t& dear_guard_training() { return field<int32_t>(0x180); }
    int32_t& dear_thug_training() { return field<int32_t>(0x184); }
    int32_t& dear_gangster_training() { return field<int32_t>(0x188); }
    int32_t& weaker_gangsters() { return field<int32_t>(0x18c); }
    int32_t& dear_warehouse() { return field<int32_t>(0x1a0); }
    int32_t& dear_restaurant() { return field<int32_t>(0x1a4); }
    int32_t& slow_ovens() { return field<int32_t>(0x1a8); }                     // like fast_ovens()
    int32_t& small_influence() { return field<int32_t>(0x1ac); }
    int32_t& dear_furnishing() { return field<int32_t>(0x1b8); }
    int32_t& dear_courses() { return field<int32_t>(0x1c0); }
    int32_t& dear_health_resorts() { return field<int32_t>(0x1c4); }
    int32_t& worse_layout() { return field<int32_t>(0x1c8); }
    int32_t& worse_recipes() { return field<int32_t>(0x1cc); }
    int32_t& dear_advertising() { return field<int32_t>(0x1d0); }
    int32_t& dear_rent() { return field<int32_t>(0x1e0); }
    int32_t& dear_supplier() { return field<int32_t>(0x1f8); }
    int32_t& dear_rats() { return field<int32_t>(0x210); }
    int32_t& dear_stink_bombs() { return field<int32_t>(0x220); }
    int32_t& dear_cockroaches() { return field<int32_t>(0x224); }
    int32_t& dear_everything() { return field<int32_t>(0x22c); }
    int32_t& dear_headquarters() { return field<int32_t>(0x230); }
    int32_t& dear_extension() { return field<int32_t>(0x234); }
    int32_t& sicklier_guards() { return field<int32_t>(0x248); }
    int32_t& weaker_guards() { return field<int32_t>(0x24c); }

    static int32_t supplier_of(int32_t packed) { return packed / 100'000 - 1; }     // -1: none
};
} // namespace pc2::sim
