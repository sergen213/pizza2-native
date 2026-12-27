#pragma once
// A player: his character, talents, tasks and advertising.
#include "sim/goals.h"
#include "sim/list.h"
#include "sim/medal.h"
#include "sim/missions.h"
#include "sim/object.h"
#include "sim/stream.h"

namespace pc2::sim {
enum class Talent : int32_t { Purchaser, Gangster, Expert, Politician, Salesperson, Guard };
class PlayerPorts;
struct Employee;
struct Player : Object {                                                // the person who leads a company
    static constexpr uint32_t kBytes = 0xb0;
    Ptr<Employee>& record() { return field<Ptr<Employee>>(0x04); }      // as if he were employed
    int32_t& company() { return field<int32_t>(0x08); }                 // number
    char* name() { return &field<char>(0x0c); }
    int32_t& missions_ended() { return field<int32_t>(0x2c); }          // with success or without
    int32_t& campaigns_won() { return field<int32_t>(0x30); }
    int32_t& unused_34() { return field<int32_t>(0x34); }               // always 0, and saved
    int32_t& crimes() { return field<int32_t>(0x38); }                  // against him that his people stopped
    int32_t* born_talents() { return &field<int32_t>(0x3c); }           // by Talent
    int32_t* learned_talents() { return &field<int32_t>(0x54); }
    static constexpr int kTalents = 6, kMostLevel = 4, kNameBytes = 32;
    int32_t* levels() { return &field<int32_t>(0x6c); }                 // of learned talents, by Talent; 0..kMostLevel
    int32_t& unused_84() { return field<int32_t>(0x84); }               // always 1, and saved
    int32_t& is_human() { return field<int32_t>(0x88); }
    List& medals() { return field<List>(0x8c); }                        // of Medal
    Ptr<Missions>& missions() { return field<Ptr<Missions>>(0xa8); }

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
    using Tasks = Goals;                                                // of the running mission
    Ptr<Tasks>& tasks() { return field<Ptr<Tasks>>(0xac); }             // nullptr for computer players
    int32_t talent(Talent t) { return learned_talents()[int(t)] + born_talents()[int(t)]; }
};
} // namespace pc2::sim
