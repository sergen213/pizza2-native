#pragma once
#include "sim/object.h"

namespace pc2::sim {
struct Map;
struct MapNode;
struct Building;

// Anybody who walks on a map: guests, staff, vermin, crooks.
struct Person : Object {
    enum Kind : int32_t {
        LastGuest = 7, GroupGuest = 0x0b, Police = 0x0d, Cleaner = 0x0e, Famous = 0x0f, CookKind = 0x11, ManagerKind = 0x12, WaiterKind = 0x13, HelperKind = 0x14,
        Beggar = 0x16, Guard = 0x17, Vermin1 = 0x1a, Vermin2 = 0x1b, Vermin3 = 0x1c, Gangster1 = 0x1d, Gangster2 = 0x1e, Gangster3 = 0x1f, Exterminator = 0x20,
        Famous2 = 0x21, Killer1 = 0x2b, Killer2 = 0x2c, Bomber = 0x2d, Demolisher = 0x2e, Saboteur = 0x2f,
    };
    enum Activity : int32_t { Standing = 0x06, Eating = 0x0d, Baking = 0x0e, Arriving = 0x18, Complaining = 0x1a, Vanishing = 0x1f, Outside1 = 0x2d, Outside2 = 0x2e, Down1 = 0x38, Down2 = 0x39 };
    enum Errand : int32_t { NoErrand = -1, Restocking = 4 };
    static constexpr int32_t kNoSlot = 0xff;

    struct Sprite : Object {
        int32_t& index() { return field<int32_t>(0x00); }
        Ptr<MapNode>& node() { return field<Ptr<MapNode>>(0x20); }
        Ptr<Object>& pictures() { return field<Ptr<Object>>(0x58); }
    };
    int32_t& woman() { return field<int32_t>(0x24); }
    int32_t& expected_rating() { return field<int32_t>(0x2c); }
    int32_t& kind() { return field<int32_t>(0x30); }
    int32_t& guest_type() { return field<int32_t>(0x34); }
    int32_t& activity() { return field<int32_t>(0x38); }
    int16_t& bubble() { return field<int16_t>(0x40); }
    int32_t& employee() { return field<int32_t>(0x50); }    // in Game::employees
    Ptr<Building>& building() { return field<Ptr<Building>>(0x74); }    // where the person is
    int32_t& next_kind() { return field<int32_t>(0x78); }
    int32_t& until_slot() { return field<int32_t>(0x7c); }  // staff: when the shift ends or the way home begins, or kNoSlot
    uint8_t& off_duty() { return field<uint8_t>(0x80); }
    uint8_t& has_to_leave() { return field<uint8_t>(0x81); }
    int32_t& target() { return field<int32_t>(0x88); }      // a tile, or the id of a stock
    int32_t& seat() { return field<int32_t>(0x8c); }        // tile
    int32_t& weapon() { return field<int32_t>(0xa0); }
    int32_t& errand() { return field<int32_t>(0xa4); }
    int32_t& opinion(int company) { return field<int32_t>(size_t(0xac + company * 4)); }
    Ptr<Map>& map() { return field<Ptr<Map>>(0xc4); }
    Ptr<Sprite>& sprite() { return field<Ptr<Sprite>>(0xc8); }
    Ptr<Building>& home() { return field<Ptr<Building>>(0xcc); }
    Ptr<Building>& last_building() { return field<Ptr<Building>>(0xf4); }
    uint8_t& waits_for_shift() { return field<uint8_t>(0x104); }
    int32_t& condition() { return field<int32_t>(0x108); }  // 1, 6: out of action
    int32_t& victim() { return field<int32_t>(0x10c); }     // id of a person
    int32_t& hired_by() { return field<int32_t>(0x110); }   // company, or -1
    int32_t& id() { return field<int32_t>(0x164); }

    bool is_outside() { return activity() == Outside1 || activity() == Outside2; }
    bool is_vermin() { return kind() >= Vermin1 && kind() <= Vermin3; }
    MapNode* node() { return sprite() ? sprite()->node().get() : nullptr; }
};
} // namespace pc2::sim
