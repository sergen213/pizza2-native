#pragma once
#include "sim/list.h"

namespace pc2::sim {
struct Building;
struct Recipe;
struct Company : Object {
    static constexpr double kMostMoney = 999'999'999.0;
    static constexpr int kMostHeadquartersLevel = 3;
    char* name() { return &field<char>(0x08); }
    int32_t& number() { return field<int32_t>(0x48); }
    int32_t& player() { return field<int32_t>(0x4c); }              // in Game::player
    int32_t& contest_entry() { return field<int32_t>(0x50); }       // -1: takes no part in the baking contest
    int32_t& contests_won() { return field<int32_t>(0x54); }
    uint16_t& automatic() { return field<uint16_t>(0x5c); }         // tasks the computer does for the player: kInventsRecipes
    int32_t& headquarters_level_since() { return field<int32_t>(0x60); } // day
    int32_t& guard_weight() { return field<int32_t>(0x64); }        // how much every guard disturbs the guests
    int32_t& guard_level() { return field<int32_t>(0x64); }
    int32_t& thug_level() { return field<int32_t>(0x68); }
    int32_t& gangster_level() { return field<int32_t>(0x6c); }
    int32_t& annoyances() { return field<int32_t>(0x70); }          // crimes
    int32_t& attacks() { return field<int32_t>(0x74); }
    int32_t& shootouts_won() { return field<int32_t>(0x78); }
    int32_t& reported_criminals() { return field<int32_t>(0x7c); }
    int32_t& gangsters_lost() { return field<int32_t>(0x80); }
    int32_t& gangsters_arrested() { return field<int32_t>(0x84); }
    int32_t& bombs_set() { return field<int32_t>(0x88); }
    int32_t* protection_price() { return &field<int32_t>(0x94); }   // these two by number of the company that pays us
    uint8_t* protects() { return &field<uint8_t>(0xac); }
    int32_t& reputation() { return field<int32_t>(0xf0); }          // percent
    double& money() { return field<double>(0x108); }
    List& recipes() { return field<List>(0x110); }
    List& campaigns() { return field<List>(0x12c); }
    List& restaurants() { return field<List>(0x148); }
    List& accounts() { return field<List>(0x164); }
    List& warehouses() { return field<List>(0x180); }
    List& scores() { return field<List>(0x19c); }                   // of Score, one for each quarter
    List& staff() { return field<List>(0x1b8); }                    // of Henchman: hired for crimes, and guards
    Ptr<Recipe>& contest_recipe() { return field<Ptr<Recipe>>(0x1d4); }
    Ptr<Building>& headquarters() { return field<Ptr<Building>>(0x1d8); }
    uint32_t& colour() { return field<uint32_t>(0x1dc); }
    int32_t& logo() { return field<int32_t>(0x1e0); }
    int32_t& hours_in_debt() { return field<int32_t>(0x1e8); }

    static constexpr uint16_t kInventsRecipes = 0x10;       // of automatic()
};
} // namespace pc2::sim
