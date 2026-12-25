#pragma once
#include "sim/missions.h"
#include "sim/object.h"

namespace pc2::sim {
enum class Talent : int32_t { Purchaser, Gangster, Expert, Politician, Salesperson, Guard };
struct Player : Object {                                                // the person who leads a company
    int32_t& company() { return field<int32_t>(0x08); }
    int32_t& crimes() { return field<int32_t>(0x38); }
    int32_t* born_talents() { return &field<int32_t>(0x3c); }           // by Talent
    int32_t* learned_talents() { return &field<int32_t>(0x54); }
    Ptr<Missions>& missions() { return field<Ptr<Missions>>(0xa8); }

    struct Tasks : Object {                                             // of the running mission
        static constexpr int kActive = 3, kFurnishedRoom = 0x0f;
        int32_t& kind(int i) { return field<int32_t>(size_t(0x04 + i * 4)); }
        int32_t& count(int of_kind) { return field<int32_t>(size_t(0x10 + of_kind * 4)); }
    };
    Ptr<Tasks>& tasks() { return field<Ptr<Tasks>>(0xac); }
    int32_t talent(Talent t) { return learned_talents()[int(t)] + born_talents()[int(t)]; }
};
} // namespace pc2::sim
