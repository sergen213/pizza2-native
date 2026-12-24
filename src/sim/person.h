#pragma once
#include "sim/object.h"

namespace pc2::sim {
struct Building;
// What somebody is, named as in the game's texts. Only those that this part mentions.
enum class Role : int32_t {
    Supplier = 0x0c, Policeman = 0x0d, Cleaner = 0x0e, JobSeeker = 0x10, Cook = 0x11, Manager = 0x12, Waiter = 0x13, ErrandBoy = 0x14,
    Exterminator = 0x20, FlyerBoy = 0x22, Resident = 0x23, Explosion = 0x2e,
};
enum class State : int32_t { Unloading = 0x18 };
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
    Bubble& bubble() { return field<Bubble>(0x40); }
    int32_t& searching() { return field<int32_t>(0x4c); }
    int32_t& employee() { return field<int32_t>(0x50); }        // id of the personal file
    int32_t& found() { return field<int32_t>(0x54); }
    int32_t& inside() { return field<int32_t>(0x74); }          // a restaurant
    Role& next_role() { return field<Role>(0x78); }
    uint8_t& sent_away() { return field<uint8_t>(0x81); }
    Ptr<Building>& aim() { return field<Ptr<Building>>(0xd0); }
    static constexpr int32_t kTimeZones = 8;                    // of three hours each
    Ptr<Building>& plan(int32_t zone) { return field<Ptr<Building>>(0xd4 + size_t(zone) * 4); }
    Ptr<Building>& pizzeria() { return field<Ptr<Building>>(0xf4); } // where he is or goes
    Ptr<Building>& building() { return field<Ptr<Building>>(0xfc); }
    int32_t& id() { return field<int32_t>(0x164); }
    Ptr<Building>& listed_in() { return field<Ptr<Building>>(0x168); }
};
} // namespace pc2::sim
