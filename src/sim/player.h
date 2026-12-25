#pragma once
#include "sim/list.h"
#include "sim/missions.h"
#include "sim/object.h"

namespace pc2::sim {
enum class Talent : int32_t { Purchaser, Gangster, Expert, Politician, Salesperson, Guard };
enum class MedalKind : int32_t { Contest, BestRestaurant, BestRoom };
struct Medal {
    uint32_t vtable;
    MedalKind kind;
    uint16_t year;
};
struct Player : Object {                                                // the person who leads a company
    int32_t& company() { return field<int32_t>(0x08); }                 // number
    int32_t* born_talents() { return &field<int32_t>(0x3c); }           // by Talent
    int32_t* learned_talents() { return &field<int32_t>(0x54); }
    int32_t& is_human() { return field<int32_t>(0x88); }
    List& medals() { return field<List>(0x8c); }
    Ptr<Missions>& missions() { return field<Ptr<Missions>>(0xa8); }

    struct Tasks : Object {                                             // of the running mission
        static constexpr int kActive = 3, kFurnishedRoom = 0x0f;
        static constexpr int32_t kTutorialEnd = 10;
        int32_t& tutorial_is_over() { return field<int32_t>(0xd0); }
        int32_t& tutorial_step() { return field<int32_t>(0xd4); }       // kTutorialEnd: over, or never begun
        int32_t& kind(int i) { return field<int32_t>(size_t(0x04 + i * 4)); }
    };
    Ptr<Tasks>& tasks() { return field<Ptr<Tasks>>(0xac); }
    int32_t talent(Talent t) { return learned_talents()[int(t)] + born_talents()[int(t)]; }
};
} // namespace pc2::sim
