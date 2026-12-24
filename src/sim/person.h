#pragma once
#include "sim/list.h"

namespace pc2::sim {
struct Building;
// What somebody is, named as in the game's texts.
enum class Role : int32_t {
    Kid = 0, Teen, Student, Lout, Yuppie, BigShot, Gothic, Tourist,         // the eight groups of guests
    Official = 0x0a, FatMan, Supplier, Policeman, Cleaner, Celebrity, JobSeeker, Cook, Manager, Waiter, ErrandBoy,
    Punk = 0x16, Guard, Mayor, Unused19, Rat = 0x1a, Cockroach, Woodworm, Gangster, Thug,
    Courier = 0x1f,                                                         // brings vermin and bombs to competitors
    Exterminator, CelebrityGuest, FlyerBoy,
    Resident = 0x23,                                                        // no name in the game; stays in his building
    StinkBomb = 0x2b, StinkBomb2, SmellBomb, Explosion, FireBomb,           // not people, but objects with a figure
};

// Why somebody visits a place.
enum class Job : int32_t {
    None = -1, Harass = 1, PlantBomb = 2, HuntVermin = 2, ReleaseRats = 3, FetchStock = 4, BlowUpHeadquarters = 5, Fight = 6, ReleaseCockroaches = 7,
    DeliverPizza = 8, ReleaseWoodworms = 9, EatFurniture = 0x0a, Wander = 0x0b, Inspect = 0x0c, PlantStinkBomb = 0x0d, Abduct = 0x0e,
    SmashFurniture = 0x0f, FrightenGuests = 0x10, PlantFireBomb = 0x11, Protect = 0x12, LeaveCity = 0x13, RaidGangsters = 0x16, RaidAll = 0x17,
    RaidStockroom = 0x1b, WaitForGang = 0x19, WaitForAnybody = 0x1a, BeatUp = 0x1c, BlowUpWarehouse = 0x1d,
};

// What somebody does when he arrives at a building outside.
enum class Errand : int32_t {
    None = 0, Visit = 1, Report = 2, GoHome = 3, CollectStock = 4, Stay = 5, FollowPlan = 6, LeaveCity = 7, HandOverPizza = 8,
    Warehouse = 9, Disappear = 0x0a, JoinRaid = 0x0b, AttackHeadquarters = 0x0c, Holiday = 0x0d,
};

struct Person : Object {
    int32_t& city() { return field<int32_t>(0x28); }
    Role& role() { return field<Role>(0x30); }
    int32_t& group() { return field<int32_t>(0x34); }           // whose taste he has
    int32_t& opinion(int company) { return field<int32_t>(0x5c + size_t(company) * 4); } // -100..100
    int32_t& inside() { return field<int32_t>(0x74); }          // a restaurant
    uint8_t& sent_away() { return field<uint8_t>(0x81); }
    Job& job() { return field<Job>(0xa4); }
    int32_t& health() { return field<int32_t>(0xa8); }
    int32_t& condition() { return field<int32_t>(0x108); }
    static constexpr int32_t kAbductedOrHurt = 0x0c;
    int32_t& partner() { return field<int32_t>(0x10c); }        // id of the other person; of guards: number of the restaurant
    int32_t& company() { return field<int32_t>(0x110); }        // gangsters, -1 = none
    int32_t& visits(int company) { return field<int32_t>(0x14c + size_t(company) * 4); }
    int32_t& id() { return field<int32_t>(0x164); }

    bool is_guest() { return role() <= Role::Tourist; }
};
} // namespace pc2::sim
