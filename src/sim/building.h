#pragma once
#include "sim/object.h"

namespace pc2::sim {
struct Influence;
struct Building : Object {
    static constexpr int32_t kPoliceStation = 0x11;
    int32_t& kind() { return field<int32_t>(0x04); }
    int32_t& company() { return field<int32_t>(0x08); }                 // number of the owner; of a police station: who controls it
    int32_t& place() { return field<int32_t>(0x24); }                   // index on the map
    Ptr<Influence>& influence() { return field<Ptr<Influence>>(0x74); }
};
} // namespace pc2::sim
