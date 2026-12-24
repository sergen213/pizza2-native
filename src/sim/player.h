#pragma once
#include "sim/list.h"

namespace pc2::sim {
struct Campaign;
struct Missions;
enum class Talent : int32_t { Purchaser, Gangster, Expert, Politician, Salesperson, Guard };
struct Player : Object {                                                // the person who leads a company
    int32_t& company() { return field<int32_t>(0x08); }                 // number
    int32_t* born_talents() { return &field<int32_t>(0x3c); }           // by Talent
    int32_t* learned_talents() { return &field<int32_t>(0x54); }
    Ptr<Missions>& missions() { return field<Ptr<Missions>>(0xa8); }
    Ptr<Campaign>& campaign() { return field<Ptr<Campaign>>(0xac); }    // 0 for computer players

    int32_t talent(Talent t) { return learned_talents()[int(t)] + born_talents()[int(t)]; }
};
} // namespace pc2::sim
