#pragma once
#include "sim/goals.h"
#include "sim/list.h"
#include "sim/missions.h"
#include "sim/object.h"

namespace pc2::sim {
enum class Talent : int32_t { Purchaser, Gangster, Expert, Politician, Salesperson, Guard };
enum class MedalKind : int32_t { Contest, BestRestaurant, BestRoom };
struct Employee;
struct Medal {
    uint32_t vtable;
    MedalKind kind;
    uint16_t year;
};
struct Player : Object {                                                // the person who leads a company
    Ptr<Employee>& file() { return field<Ptr<Employee>>(0x04); }        // his own personal file, with his portrait
    struct Record { int32_t unknown[16], hours; };
    Ptr<Record>& record() { return field<Ptr<Record>>(0x04); }
    int32_t& company() { return field<int32_t>(0x08); }                 // number
    char* name() { return &field<char>(0x0c); }
    int32_t& missions_won() { return field<int32_t>(0x2c); }
    int32_t& campaigns_won() { return field<int32_t>(0x30); }
    int32_t* born_talents() { return &field<int32_t>(0x3c); }           // by Talent
    int32_t* learned_talents() { return &field<int32_t>(0x54); }
    int32_t& is_human() { return field<int32_t>(0x88); }
    List& medals() { return field<List>(0x8c); }                        // of Medal
    Ptr<Missions>& missions() { return field<Ptr<Missions>>(0xa8); }

    using Tasks = Goals;                                                // of the running mission
    Ptr<Tasks>& tasks() { return field<Ptr<Tasks>>(0xac); }             // nullptr for computer players
    int32_t talent(Talent t) { return learned_talents()[int(t)] + born_talents()[int(t)]; }
};
} // namespace pc2::sim
