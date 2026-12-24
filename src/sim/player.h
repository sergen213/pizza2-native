#pragma once
#include "sim/list.h"

namespace pc2::sim {
enum class Talent : int32_t { Purchaser, Gangster, Expert, Politician, Salesperson, Guard };
enum class MedalKind : int32_t { Contest, BestRestaurant, BestRoom };
struct Medal {
    uint32_t vtable;
    MedalKind kind;
    uint16_t year;
};
// Events and gifts of the mission system.
struct Missions : Object {
    int32_t& mayor_gifts() { return field<int32_t>(0xf8); }         // while there are any the mayor prefers the player to every sponsor
};

struct Player : Object {                                            // the person who leads a company
    int32_t& company() { return field<int32_t>(0x08); }             // number
    int32_t* born_talents() { return &field<int32_t>(0x3c); }       // by Talent
    int32_t* learned_talents() { return &field<int32_t>(0x54); }
    int32_t& is_human() { return field<int32_t>(0x88); }
    List& medals() { return field<List>(0x8c); }
    Ptr<Missions>& missions() { return field<Ptr<Missions>>(0xa8); }

    int32_t talent(Talent t) { return learned_talents()[int(t)] + born_talents()[int(t)]; }
};
} // namespace pc2::sim
