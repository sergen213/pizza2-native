#pragma once
#include "sim/object.h"

namespace pc2::sim {
struct Advertising : Object {
    enum class Kind : int32_t { Company = 1, Restaurant = 2, Poster = 3 };
    int32_t& running() { return field<int32_t>(0x04); }
    Kind& kind() { return field<Kind>(0x08); }
    int32_t& restaurant() { return field<int32_t>(0x0c); }          // id, when it is for one restaurant
    int32_t& place() { return field<int32_t>(0x2c); }               // of the poster, on the map
};
} // namespace pc2::sim
