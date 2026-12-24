#pragma once
#include "sim/list.h"
#include "sim/object.h"

namespace pc2::sim {
// A house in a city. Its list holds the ids of the people inside.
struct Building : Object {
    enum Use : int32_t { RestaurantUse = 0x0f };
    int32_t& use() { return field<int32_t>(0x04); }
    int32_t& tile() { return field<int32_t>(0x24); }
    int32_t& city() { return field<int32_t>(0x28); }
    int32_t& entrance() { return field<int32_t>(0x54); }
    struct RentedRoom : Object {
        static constexpr uint32_t kBytes = 0x20;
        int32_t& advertising() { return field<int32_t>(0x18); }
    };
    Ptr<RentedRoom>& room() { return field<Ptr<RentedRoom>>(0x74); }
    List& people() { return field<List>(0x78); }
    int32_t& locked() { return field<int32_t>(0x94); }  // nobody may enter
};
} // namespace pc2::sim
