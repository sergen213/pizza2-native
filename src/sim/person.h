#pragma once
#include "sim/object.h"

namespace pc2::sim {
struct Building;
struct Figure;
struct Map;
// What somebody is, named as in the game's texts. Only those that this part mentions.
enum class Role : int32_t {
    Kid = 0, Teen, Student, Lout, Yuppie, BigShot, Gothic, Tourist,         // the eight groups of guests
    Official = 0x0a, FatMan = 0x0b, Supplier = 0x0c, Policeman = 0x0d, Cleaner = 0x0e, Celebrity = 0x0f, JobSeeker = 0x10, Punk = 0x16, Guard = 0x17, Mayor = 0x18,
    Gangster = 0x1d, Thug = 0x1e, Courier = 0x1f, Exterminator = 0x20, CelebrityGuest = 0x21, FlyerBoy = 0x22, Resident = 0x23, Explosion = 0x2e,
};
constexpr int kGuestGroups = 8;
enum class State : int32_t { AtBuilding = 4, Deciding = 5, GoingToWork = 8, Arrived = 0x18, WaitingForCourier = 0x1a, Dying = 0x2d, Gone = 0x2e, Unloading = 0x34 };
// Why somebody visits a place.
enum class Job : int32_t { None = -1, RaidGangsters = 0x16, RaidAll = 0x17, DeliverStock = 0x18, RaidStockroom = 0x1b };
enum class Errand : int32_t { Visit = 1, GoHome = 3 };
// Wishes, complaints and signs above the head.
enum class Bubble : int16_t {
    None = -1, FetchesStock = 0x10, OnThePhone = 0x11, Dismissed = 0x13, InTraining = 0x21, Exhausted = 0x24, OnLeave = 0x25, Unmotivated = 0x26, InTreatment = 0x27,
};

struct Person : Object {
    static constexpr uint32_t kBytes = 0x16c;
    char* name() { return &field<char>(0x04); }
    int32_t& look() { return field<int32_t>(0x24); }            // the lowest bit is the sex
    int32_t& city() { return field<int32_t>(0x28); }
    Role& role() { return field<Role>(0x30); }
    int32_t& group() { return field<int32_t>(0x34); }           // whose taste he has
    State& state() { return field<State>(0x38); }
    Bubble& bubble() { return field<Bubble>(0x40); }
    int32_t& searching() { return field<int32_t>(0x4c); }
    int32_t& employee() { return field<int32_t>(0x50); }        // id of the personal file
    int32_t& found() { return field<int32_t>(0x54); }
    int32_t& squad() { return field<int32_t>(0x58); }           // of a policeman
    int32_t& opinion(int32_t company) { return field<int32_t>(0x5c + size_t(company) * 4); } // -100..100
    int32_t& inside() { return field<int32_t>(0x74); }          // a restaurant
    Role& next_role() { return field<Role>(0x78); }
    uint8_t& sent_away() { return field<uint8_t>(0x81); }
    Ptr<Building>& aim() { return field<Ptr<Building>>(0xd0); }
    static constexpr int32_t kTimeZones = 8;                    // of three hours each
    Ptr<Building>& plan(int32_t zone) { return field<Ptr<Building>>(0xd4 + size_t(zone) * 4); }
    Ptr<Building>& pizzeria() { return field<Ptr<Building>>(0xf4); } // where he is or goes
    Ptr<Building>& building() { return field<Ptr<Building>>(0xfc); }
    int32_t& target() { return field<int32_t>(0x8c); }          // piece of furniture, person or company
    int32_t& counter() { return field<int32_t>(0x98); }         // steps to wait
    int32_t& has_plan() { return field<int32_t>(0xa0); }
    Job& job() { return field<Job>(0xa4); }
    Ptr<Map>& map() { return field<Ptr<Map>>(0xc4); }
    Ptr<Figure>& figure() { return field<Ptr<Figure>>(0xc8); }
    Ptr<Building>& home() { return field<Ptr<Building>>(0xcc); }
    Ptr<Building>& assignment() { return field<Ptr<Building>>(0x100); }
    uint8_t& hidden() { return field<uint8_t>(0x104); }         // in a building
    int32_t& condition() { return field<int32_t>(0x108); }
    static constexpr int32_t kAtEvent = 10, kLeaving = 11;      // in the stadium; his work is done
    int32_t& partner() { return field<int32_t>(0x10c); }        // officials: the office. Policemen: their weapon
    int32_t& id() { return field<int32_t>(0x164); }
    Ptr<Building>& listed_in() { return field<Ptr<Building>>(0x168); }

    bool is_guest() { return role() <= Role::Tourist; }
    bool is_dead() { return state() == State::Dying || state() == State::Gone; }
};
} // namespace pc2::sim
