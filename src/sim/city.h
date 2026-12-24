#pragma once
#include "sim/building.h"
#include "sim/list.h"
#include "sim/map.h"

namespace pc2::sim {
// The police have found gangsters or their goods in a restaurant.
struct Raid : Object {
    static constexpr size_t kBytes = 0x18;
    int32_t& officers() { return field<int32_t>(0x08); }
    int32_t& killed() { return field<int32_t>(0x0c); }
    int32_t& returned() { return field<int32_t>(0x10); }
};
enum class RaidResult : int32_t { AllKilled = 1, Over = 2 };

struct City : Object {
    int32_t& inspections(int company) { return field<int32_t>(0xce0 + size_t(company) * 4); }
    Ptr<Map>& map() { return field<Ptr<Map>>(0xfa8); }
    List& buildings() { return field<List>(0xfac); }
    int32_t& people_killed() { return field<int32_t>(0x10ac); }
    int32_t& gangsters_jailed() { return field<int32_t>(0x10b0); }
    int32_t& fire_bombs() { return field<int32_t>(0x10b8); }
    Raid& raid(int i) { return field<Raid>(0x10d0 + size_t(i) * Raid::kBytes); }
};
} // namespace pc2::sim
