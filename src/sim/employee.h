#pragma once
#include "sim/object.h"

namespace pc2::sim {
// The personal file of somebody who is or wants to be employed.
struct Employee : Object {
    int32_t& age() { return field<int32_t>(0x38); }
    int32_t& person() { return field<int32_t>(0x814); }     // id
    uint8_t& profession() { return field<uint8_t>(0x824); }
    static constexpr int kProfessions = 4;
};
} // namespace pc2::sim
