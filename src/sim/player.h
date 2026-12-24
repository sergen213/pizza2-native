#pragma once
#include "sim/object.h"

namespace pc2::sim {
// The person behind a company: the user or one of the computer players.
struct Player : Object {
    int32_t& company() { return field<int32_t>(0x08); }
    // Two values that add up and lower every rating of the restaurants by 3 percent each.
    int32_t& rating_malus() { return field<int32_t>(0x44); }
    int32_t& extra_rating_malus() { return field<int32_t>(0x5c); }
    struct Missions : Object {      // counters of bonuses and penalties that the user has at the moment
        int32_t& fast_ovens() { return field<int32_t>(0xc8); }
        int32_t& layout_bonus() { return field<int32_t>(0xe4); }
        int32_t& slow_ovens() { return field<int32_t>(0x1a8); }
        int32_t& layout_malus() { return field<int32_t>(0x1c8); }
    };
    Ptr<Missions>& missions() { return field<Ptr<Missions>>(0xa8); }
    struct Tasks : Object {
        static constexpr int kActive = 3, kCustomWalls = 0x0f;
        int32_t& kind(int i) { return field<int32_t>(size_t(0x04 + i * 4)); }
    };
    Ptr<Tasks>& tasks() { return field<Ptr<Tasks>>(0xac); }
};
} // namespace pc2::sim
