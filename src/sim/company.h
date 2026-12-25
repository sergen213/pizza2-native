#pragma once
#include "sim/list.h"

namespace pc2::sim {
struct Company : Object {
    static constexpr double kMostMoney = 999'999'999.0;
    int32_t& number() { return field<int32_t>(0x48); }
    int32_t& player() { return field<int32_t>(0x4c); }      // in Game::player
    int32_t& guard_weight() { return field<int32_t>(0x64); }// how much every guard disturbs the guests
    double& money() { return field<double>(0x108); }
    List& recipes() { return field<List>(0x110); }
    List& campaigns() { return field<List>(0x12c); }
    List& restaurants() { return field<List>(0x148); }
    List& warehouses() { return field<List>(0x180); }
    List& accounts() { return field<List>(0x164); }
    int32_t& hours_in_debt() { return field<int32_t>(0x1e8); }
};
} // namespace pc2::sim
