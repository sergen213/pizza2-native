#pragma once
#include "sim/list.h"

namespace pc2::sim {
struct City : Object {
    float& price_level() { return field<float>(0x94); }
    float& wealth() { return field<float>(0x98); }
    int32_t& taste(int32_t kind, int32_t group) { return field<int32_t>(0x280 + size_t((kind - 1) * 8 + group) * 4); } // kind of ingredient, from 1
};
} // namespace pc2::sim
