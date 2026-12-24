#pragma once
#include "sim/list.h"

namespace pc2::sim {
struct Building;
struct Warehouse : Object {
    static constexpr uint32_t kBytes = 0x150;
    int32_t& company() { return field<int32_t>(0x24); }
    int32_t& city() { return field<int32_t>(0x28); }
    int32_t& level() { return field<int32_t>(0x2c); }                   // size, 0..2
    Ptr<Building>& building() { return field<Ptr<Building>>(0x34); }
    uint8_t& is_built() { return field<uint8_t>(0x3c); }                // built, not leased
    int32_t& rent() { return field<int32_t>(0x40); }                    // for a day
};
} // namespace pc2::sim
