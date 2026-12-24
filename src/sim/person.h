#pragma once
#include "sim/object.h"

namespace pc2::sim {
struct Building;
struct Figure;
struct Map;
// What somebody is, named as in the game's texts. Only those that rules of the city mention.
enum class Role : int32_t {
    Kid = 0, Teen, Student, Lout, Yuppie, BigShot, Gothic, Tourist,         // the eight groups of guests
    Official = 0x0a, Supplier = 0x0c, Policeman = 0x0d, Guard = 0x17, Mayor = 0x18, Gangster = 0x1d, Thug = 0x1e, Courier = 0x1f,
};
constexpr int kGuestGroups = 8;
enum class State : int32_t { Arrived = 0x18, WaitingForCourier = 0x1a, Dying = 0x2d, Gone = 0x2e, Unloading = 0x34 };
// Why somebody visits a place.
enum class Job : int32_t { None = -1, Inspect = 0x0c, RaidGangsters = 0x16, RaidAll = 0x17, Unload = 0x18, RaidStockroom = 0x1b };
enum class Condition : int32_t { None = -1, AtEvent = 10 };

struct Person : Object {
    static constexpr int kPlans = 8;                                // places for the parts of the day
    char* name() { return &field<char>(0x04); }
    int32_t& look() { return field<int32_t>(0x24); }                // the lowest bit is the sex
    int32_t& city() { return field<int32_t>(0x28); }
    Role& role() { return field<Role>(0x30); }
    int32_t& group() { return field<int32_t>(0x34); }               // whose taste he has
    State& state() { return field<State>(0x38); }
    int32_t& squad() { return field<int32_t>(0x58); }               // of a policeman
    int32_t& opinion(int32_t company) { return field<int32_t>(0x5c + size_t(company) * 4); } // -100..100
    int32_t& inside() { return field<int32_t>(0x74); }              // a restaurant
    int32_t& counter() { return field<int32_t>(0x98); }             // steps to wait
    int32_t& has_plan() { return field<int32_t>(0xa0); }
    Job& job() { return field<Job>(0xa4); }
    Ptr<Map>& map() { return field<Ptr<Map>>(0xc4); }
    Ptr<Figure>& figure() { return field<Ptr<Figure>>(0xc8); }
    Ptr<Building>& home() { return field<Ptr<Building>>(0xcc); }
    Ptr<Building>* plan() { return &field<Ptr<Building>>(0xd4); }   // [kPlans]
    Ptr<Building>& assignment() { return field<Ptr<Building>>(0x100); }
    uint8_t& hidden() { return field<uint8_t>(0x104); }             // in a building
    Condition& condition() { return field<Condition>(0x108); }
    int32_t& office() { return field<int32_t>(0x10c); }             // of an official
    int32_t& weapon() { return field<int32_t>(0x10c); }             // of a policeman

    bool is_guest() { return role() <= Role::Tourist; }
    bool is_dead() { return state() == State::Dying || state() == State::Gone; }
};
} // namespace pc2::sim
