#pragma once
#include "sim/object.h"

namespace pc2::sim {
// What a company advertises. What it does to the people around a house is its Influence.
struct AdCampaign : Object {
    static constexpr uint32_t kBytes = 0x30;
    enum class Kind : int32_t { Company = 1, Restaurant = 2, Poster = 3 };
    int32_t& running() { return field<int32_t>(0x04); }
    Kind& kind() { return field<Kind>(0x08); }
    int32_t& restaurant() { return field<int32_t>(0x0c); }              // id, when it is for one restaurant
    int32_t& slogan() { return field<int32_t>(0x10); }                  // 0..12, 0: none
    int32_t& means() { return field<int32_t>(0x14); }                   // four bits: extras that make it work better, or not
    int32_t& ingredient() { return field<int32_t>(0x18); }              // that guests shall like, plus 1; 0: none
    int32_t& against() { return field<int32_t>(0x1c); }                 // number of a company, -1: nobody
    int32_t& daily_cost() { return field<int32_t>(0x20); }              // a day is a quarter
    int32_t& effect() { return field<int32_t>(0x28); }                  // negative: bad advertising
    int32_t& place() { return field<int32_t>(0x2c); }                   // of the poster, on the map
};
} // namespace pc2::sim
