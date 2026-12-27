#pragma once
#include <cstdint>

namespace pc2::sim {
// The beginning of a file with a saved game, for the lists of them.
struct SaveHead {
    struct Time { uint16_t year, month, weekday, day, hour, minute, second, ms; };
    enum Place : uint8_t { Nobody = 0, User = 1, SomebodyElse = 2 };
    static constexpr int kPlaces = 6;
    static constexpr uint32_t kMagic = 0x13738317, kUnusedValue = 0x11;

    char title[64], company[64], player[64];
    uint8_t companies;
    Place places[kPlaces];                                  // who leads each company
    uint8_t padding;
    int32_t hour, minute, quarter, year;                    // of the game, quarter from 0
    Time saved_at;
    uint32_t unused_e8, magic;                              // the first is always kUnusedValue, and nobody reads it
};
static_assert(sizeof(SaveHead) == 0xf0);
} // namespace pc2::sim
