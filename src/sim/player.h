#pragma once
#include "sim/list.h"
#include "sim/missions.h"
#include "sim/object.h"
#include "sim/stream.h"

namespace pc2::sim {
enum class Talent : int32_t { Purchaser, Gangster, Expert, Politician, Salesperson, Guard };
enum class MedalKind : int32_t { Contest, BestRestaurant, BestRoom };
struct Medal {
    uint32_t vtable;
    MedalKind kind;
    uint16_t year;
};
class PlayerPorts;
struct Employee;
struct Player : Object {                                                // the person who leads a company
    static constexpr uint32_t kBytes = 0xb0;
    Ptr<Employee>& file() { return field<Ptr<Employee>>(0x04); }        // his own personal file, with his portrait
    int32_t& company() { return field<int32_t>(0x08); }                 // number
    int32_t& crimes() { return field<int32_t>(0x38); }
    int32_t* born_talents() { return &field<int32_t>(0x3c); }           // by Talent
    int32_t* learned_talents() { return &field<int32_t>(0x54); }
    static constexpr int kTalents = 6, kMostLevel = 4;
    int32_t* levels() { return &field<int32_t>(0x6c); }                 // of learned talents, by Talent; 0..kMostLevel
    int32_t& is_human() { return field<int32_t>(0x88); }
    List& medals() { return field<List>(0x8c); }
    Ptr<Missions>& missions() { return field<Ptr<Missions>>(0xa8); }

    struct Tasks : Object {                                             // of the running mission
        static constexpr int kActive = 3, kFurnishedRoom = 0x0f;
        static constexpr uint32_t kBytes = 0xd8;
        int32_t& kind(int i) { return field<int32_t>(size_t(0x04 + i * 4)); }
        int32_t& count(int of_kind) { return field<int32_t>(size_t(0x10 + of_kind * 4)); }
        uint8_t& without_missions() { return field<uint8_t>(0xcc); }
        int32_t& is_over() { return field<int32_t>(0xd0); }
        int32_t& hours() { return field<int32_t>(0xd4); }
    };
    Ptr<Tasks>& tasks() { return field<Ptr<Tasks>>(0xac); }

    // player.cpp
    void create();
    void create(Reader&);                                               // from a saved game
    void save(Writer&);
    void* destroy_and_release(int32_t release);                         // original code calls it through the vtable
    void become_computer();
    void create_missions();
    void take_choice();                                                 // what the user chose in the start windows
    void pass_hour(int32_t hour);
    int32_t violence();                                                 // of his company's gangsters since the start of the game
    int32_t talent(Talent t) { return learned_talents()[int(t)] + born_talents()[int(t)]; }
};
} // namespace pc2::sim
