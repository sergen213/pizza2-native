#pragma once
#include "sim/list.h"
#include "sim/missions.h"

namespace pc2::sim {
enum class Talent : int32_t { Purchaser, Gangster, Expert, Politician, Salesperson, Guard };
struct Medal {
    uint32_t vtable;
    int32_t kind;                                                       // 0..2
    uint16_t year;
};
struct Player : Object {                                                // the person who leads a company
    struct Record { int32_t unknown[16], hours; };
    Ptr<Record>& record() { return field<Ptr<Record>>(0x04); }
    int32_t& company() { return field<int32_t>(0x08); }                 // number
    char* name() { return &field<char>(0x0c); }
    int32_t* born_talents() { return &field<int32_t>(0x3c); }           // by Talent
    int32_t* learned_talents() { return &field<int32_t>(0x54); }
    List& medals() { return field<List>(0x8c); }
    Ptr<Missions>& missions() { return field<Ptr<Missions>>(0xa8); }
    Ptr<Campaign>& campaign() { return field<Ptr<Campaign>>(0xac); }    // 0 for computer players

    int32_t talent(Talent t) { return learned_talents()[int(t)] + born_talents()[int(t)]; }
};
} // namespace pc2::sim
