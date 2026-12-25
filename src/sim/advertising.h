#pragma once
#include "sim/object.h"

namespace pc2::sim {
// The signs on the house of a restaurant, larger with its room. A campaign of a company has a longer form of the same class.
struct Advertising : Object {
    static constexpr uint32_t kBytes = 0x20;
    enum class Kind : int32_t { Company = 1, Restaurant = 2, Poster = 3 };
    int32_t& running() { return field<int32_t>(0x04); }
    Kind& kind() { return field<Kind>(0x08); }
    int32_t& base() { return field<int32_t>(0x08); }                // of signs: from the size of the building
    int32_t& restaurant() { return field<int32_t>(0x0c); }          // id, when it is for one restaurant
    int32_t& effect() { return field<int32_t>(0x18); }              // on guests, 60 for one step
    int32_t& place() { return field<int32_t>(0x2c); }               // of the poster, on the map
};
} // namespace pc2::sim
