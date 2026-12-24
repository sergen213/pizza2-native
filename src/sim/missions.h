#pragma once
#include "sim/object.h"

namespace pc2::sim {
// Rewards and punishments that the missions left behind. Most are counters: how often it may still happen, or how strong it is.
struct Missions : Object {
    int32_t& free_furnishing() { return field<int32_t>(0xd4); }         // by the computer, the next one
    int32_t& dear_furnishing() { return field<int32_t>(0x1b8); }
};
} // namespace pc2::sim
