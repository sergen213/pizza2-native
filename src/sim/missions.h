#pragma once
#include "sim/object.h"

namespace pc2::sim {
// Rewards and punishments that the missions left behind. Most are counters: how often it may still happen, or how strong it is.
struct Missions : Object {
    int32_t& stronger_gangsters() { return field<int32_t>(0xa8); }
    int32_t& expected_visitors() { return field<int32_t>(0xb8); }       // Role::CelebrityGuest
    int32_t& free_warehouse() { return field<int32_t>(0xbc); }                  // the next one
    int32_t& free_restaurant() { return field<int32_t>(0xc0); }
    int32_t& larger_influence() { return field<int32_t>(0xc4); }
    int32_t& better_recipes() { return field<int32_t>(0xe8); }
    int32_t& free_advertising() { return field<int32_t>(0xec); }
    int32_t& is_mayor() { return field<int32_t>(0xf8); }
    int32_t& half_rent() { return field<int32_t>(0xfc); }
    int32_t& no_rent() { return field<int32_t>(0x10c); }
    int32_t& cheap_supplier() { return field<int32_t>(0x114); }         // see supplier_of()
    int32_t& cheap_restaurant() { return field<int32_t>(0x120); }
    int32_t& cheap_headquarters() { return field<int32_t>(0x14c); }
    int32_t& free_headquarters() { return field<int32_t>(0x15c); }
    int32_t& healthier_guards() { return field<int32_t>(0x164); }
    int32_t& stronger_guards() { return field<int32_t>(0x168); }
    int32_t& dear_guard_training() { return field<int32_t>(0x180); }
    int32_t& weaker_gangsters() { return field<int32_t>(0x18c); }
    int32_t& dear_warehouse() { return field<int32_t>(0x1a0); }
    int32_t& dear_restaurant() { return field<int32_t>(0x1a4); }
    int32_t& small_influence() { return field<int32_t>(0x1ac); }
    int32_t& worse_recipes() { return field<int32_t>(0x1cc); }
    int32_t& dear_advertising() { return field<int32_t>(0x1d0); }
    int32_t& dear_rent() { return field<int32_t>(0x1e0); }
    int32_t& dear_supplier() { return field<int32_t>(0x1f8); }
    int32_t& dear_headquarters() { return field<int32_t>(0x230); }
    int32_t& sicklier_guards() { return field<int32_t>(0x248); }
    int32_t& weaker_guards() { return field<int32_t>(0x24c); }

    static int32_t supplier_of(int32_t packed) { return packed / 100'000 - 1; }     // -1: none
};
struct Campaign : Object {
    static constexpr int kGoals = 3;
    static constexpr int32_t kStayInBusiness = 0x1c, kProtectionMoney = 0x1a;       // kinds of goals
    int32_t* goals() { return &field<int32_t>(0x04); }                  // kinds
    int32_t* progress() { return &field<int32_t>(0x10); }               // by kind of goal
    uint8_t* achieved() { return &field<uint8_t>(0xc4); }               // by position
    int32_t& is_over() { return field<int32_t>(0xd0); }
};
} // namespace pc2::sim
