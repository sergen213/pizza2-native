#pragma once
#include "sim/object.h"

namespace pc2::sim {
// The circle around a building in which it attracts guests.
struct Influence : Object {
    int32_t& base() { return field<int32_t>(0x08); }
};
} // namespace pc2::sim
