#pragma once
#include "sim/object.h"

namespace pc2::sim {
struct Building;
struct Restaurant : Object {
    char* name() { return &field<char>(0x04); }
    int32_t& company() { return field<int32_t>(0x30); }             // number
    int32_t& city() { return field<int32_t>(0x34); }
    int32_t& size() { return field<int32_t>(0x38); }                // 0..2
    int32_t& id() { return field<int32_t>(0x3c); }
    int32_t& rent() { return field<int32_t>(0x14b0); }              // for a day
    Ptr<Building>& building() { return field<Ptr<Building>>(0x16f0); }
};
} // namespace pc2::sim
