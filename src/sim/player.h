#pragma once
#include "sim/goals.h"
#include "sim/list.h"
#include "sim/medal.h"
#include "sim/missions.h"
#include "sim/object.h"

namespace pc2::sim {
enum class Talent : int32_t { Purchaser, Gangster, Expert, Politician, Salesperson, Guard };
struct Employee;
struct Player : Object {                                                // the person who leads a company
    struct Record { int32_t unknown[16], hours; };
    Ptr<Record>& record() { return field<Ptr<Record>>(0x04); }
    Ptr<Employee>& file() { return field<Ptr<Employee>>(0x04); }        // the same, his personal file with his portrait
    int32_t& company() { return field<int32_t>(0x08); }                 // number
    char* name() { return &field<char>(0x0c); }
    int32_t& missions_ended() { return field<int32_t>(0x2c); }          // with success or without
    int32_t& campaigns_won() { return field<int32_t>(0x30); }
    int32_t* born_talents() { return &field<int32_t>(0x3c); }           // by Talent
    int32_t* learned_talents() { return &field<int32_t>(0x54); }
    int32_t& is_human() { return field<int32_t>(0x88); }
    List& medals() { return field<List>(0x8c); }                        // of Medal
    int32_t& points() { return field<int32_t>(0xa0); }
    Ptr<Missions>& missions() { return field<Ptr<Missions>>(0xa8); }

    using Tasks = Goals;                                                // of the running mission
    Ptr<Tasks>& tasks() { return field<Ptr<Tasks>>(0xac); }             // nullptr for computer players
    int32_t talent(Talent t) { return learned_talents()[int(t)] + born_talents()[int(t)]; }
};
} // namespace pc2::sim
