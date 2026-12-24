#pragma once
#include "sim/list.h"

namespace pc2::sim {
struct Building;
struct Company : Object {
    char* name() { return &field<char>(0x08); }                         // 64 characters
    int32_t& number() { return field<int32_t>(0x48); }
    int32_t& player_number() { return field<int32_t>(0x4c); }
    uint16_t& automatic() { return field<uint16_t>(0x5c); }             // tasks the computer does for the player
    int32_t& guard_level() { return field<int32_t>(0x64); }
    int32_t& thug_level() { return field<int32_t>(0x68); }
    int32_t& gangster_level() { return field<int32_t>(0x6c); }
    int32_t& annoyances() { return field<int32_t>(0x70); }              // crimes
    int32_t& attacks() { return field<int32_t>(0x74); }
    int32_t& shootings() { return field<int32_t>(0x78); }
    int32_t* protection_price() { return &field<int32_t>(0x94); }       // these two by number of the company that pays us
    uint8_t* protects() { return &field<uint8_t>(0xac); }
    uint8_t* medals_won() { return &field<uint8_t>(0xe4); }             // [10]
    int32_t* esteem() { return &field<int32_t>(0xf0); }                 // [3], percent
    int32_t& missions_achieved() { return field<int32_t>(0xfc); }
    int32_t& missions_failed() { return field<int32_t>(0x100); }
    double& cash() { return field<double>(0x108); }
    List& recipes() { return field<List>(0x110); }
    List& advertising() { return field<List>(0x12c); }
    List& restaurants() { return field<List>(0x148); }
    List& warehouses() { return field<List>(0x180); }
    List& staff() { return field<List>(0x1b8); }                        // hired for crimes, and guards
    Ptr<Building>& headquarters() { return field<Ptr<Building>>(0x1d8); }

    static constexpr uint16_t kInventsRecipes = 0x10;                   // of automatic()
};
} // namespace pc2::sim
