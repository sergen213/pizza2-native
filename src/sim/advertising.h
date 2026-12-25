#pragma once
#include "sim/object.h"

namespace pc2::sim {
// The signs on the house of a restaurant, larger with its room.
struct Advertising : Object {
    static constexpr uint32_t kBytes = 0x20;
    int32_t& base() { return field<int32_t>(0x08); }        // from the size of the building
    int32_t& effect() { return field<int32_t>(0x18); }      // on guests, 60 for one step
};
} // namespace pc2::sim
