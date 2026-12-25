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
    struct Record { int32_t unknown[16], hours; };
    Ptr<Record>& record() { return field<Ptr<Record>>(0x04); }
    int32_t& company() { return field<int32_t>(0x08); }                 // number
    char* name() { return &field<char>(0x0c); }
    int32_t* born_talents() { return &field<int32_t>(0x3c); }           // by Talent
    int32_t* learned_talents() { return &field<int32_t>(0x54); }
    int32_t& is_human() { return field<int32_t>(0x88); }
    List& medals() { return field<List>(0x8c); }                        // of Medal
    Ptr<Missions>& missions() { return field<Ptr<Missions>>(0xa8); }

    struct Tasks : Object {                                             // of the running mission
        static constexpr int kActive = 3, kFurnishedRoom = 0x0f, kProtectionMoney = 0x1a, kStayInBusiness = 0x1c;
        int32_t& kind(int i) { return field<int32_t>(size_t(0x04 + i * 4)); }
        int32_t& progress(int of_kind) { return field<int32_t>(size_t(0x10 + of_kind * 4)); }
        uint8_t& achieved(int i) { return field<uint8_t>(size_t(0xc4 + i)); }
        int32_t& is_over() { return field<int32_t>(0xd0); }
    };
    Ptr<Tasks>& tasks() { return field<Ptr<Tasks>>(0xac); }             // nullptr for computer players
    int32_t talent(Talent t) { return learned_talents()[int(t)] + born_talents()[int(t)]; }
};
} // namespace pc2::sim
