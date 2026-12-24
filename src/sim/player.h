#pragma once
#include "sim/missions.h"
#include "sim/object.h"

namespace pc2::sim {
// What a mission asks for besides money.
struct Goals : Object {
    static constexpr int kSlots = 3;
    int32_t& goal(int slot) { return field<int32_t>(0x04 + size_t(slot) * 4); }
    int32_t& count(int goal_number) { return field<int32_t>(0x10 + size_t(goal_number) * 4); }
};
enum class Talent : int32_t { Purchaser, Gangster, Expert, Politician, Salesperson, Guard };
struct Player : Object {                                                // the person who leads a company
    int32_t& company() { return field<int32_t>(0x08); }
    int32_t& crimes() { return field<int32_t>(0x38); }
    int32_t* born_talents() { return &field<int32_t>(0x3c); }           // by Talent
    int32_t* learned_talents() { return &field<int32_t>(0x54); }
    Ptr<Missions>& missions() { return field<Ptr<Missions>>(0xa8); }
    Ptr<Goals>& goals() { return field<Ptr<Goals>>(0xac); }

    int32_t talent(Talent t) { return learned_talents()[int(t)] + born_talents()[int(t)]; }
};
} // namespace pc2::sim
