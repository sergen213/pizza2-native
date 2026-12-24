#pragma once
#include "sim/object.h"

namespace pc2::sim {
struct Building;
// VisitorOfTheBest goes to the best restaurant after every quarter, MissionVisitor to one of the player's when a mission asks for it.
enum class PersonKind : int32_t { VisitorOfTheBest = 0x0b, Celebrity = 0x0f, Punk = 0x16, Guard = 0x17, Gangster = 0x1d, Thug = 0x1e, Courier = 0x1f, MissionVisitor = 0x21 };
// What the people of a company's underworld are told to do.
enum class Task : int32_t {
    None = -1, CauseTrouble = 1, Graffiti = 2, Rats = 3, BombHeadquarters = 5, AttackHeadquarters = 6, Cockroaches = 7, Woodworms = 9, StinkBomb = 13,
    Kidnapping = 14, DestroyEverything = 15, Attack = 16, Bomb = 17, GuardRestaurant = 18, DemandProtectionMoney = 25, CollectProtectionMoney = 26, BombWarehouse = 29
};

struct Person : Object {
    PersonKind& kind() { return field<PersonKind>(0x30); }
    int32_t& staff_id() { return field<int32_t>(0x50); }                // in Game::staff
    int32_t& inside() { return field<int32_t>(0x74); }                  // in a building; then building() is where
    uint8_t& leaves() { return field<uint8_t>(0x81); }                  // a person inside comes out
    Task& task() { return field<Task>(0xa4); }
    int32_t& health() { return field<int32_t>(0xa8); }                  // percent
    Ptr<Building>& home() { return field<Ptr<Building>>(0xcc); }
    Ptr<Building>& building() { return field<Ptr<Building>>(0xf4); }
    Ptr<Building>& stands_at() { return field<Ptr<Building>>(0xfc); }
    uint8_t& has_arrived() { return field<uint8_t>(0x104); }            // at the building stands_at()
    int32_t& restaurant() { return field<int32_t>(0x10c); }             // id of the guarded restaurant or -1
    int32_t& company() { return field<int32_t>(0x110); }                // number of the employer or -1
    int32_t& id() { return field<int32_t>(0x164); }

    Building* whereabouts() { return (inside() ? building() : stands_at()).get(); }
};
} // namespace pc2::sim
