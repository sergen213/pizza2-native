#pragma once
#include "sim/list.h"
#include "sim/object.h"

namespace pc2::sim {
struct Map;
struct City : Object {
    // Midday temperature of a quarter of the year. The original reads the lowest byte of an integer in most places.
    int8_t noon_temperature(int quarter) { return field<int8_t>(size_t(0xa4 + quarter * 4)); }
    // How much the guest types like the music in a restaurant, 0..8.
    int32_t* music_taste(int music) { return &field<int32_t>(size_t(0xe0 + music * 0x20)); }        // [8]
    int32_t* furniture_taste(int group) { return &field<int32_t>(size_t(0x200 + group * 0x20)); }   // [8], group 0..3
    int32_t& demand(int company) { return field<int32_t>(size_t(0xcc8 + company * 4)); }
    Ptr<Map>& map() { return field<Ptr<Map>>(0xfa8); }
    List& buildings() { return field<List>(0xfac); }
};
} // namespace pc2::sim
