#pragma once
// Mixing of colours with coverage, for all that draws.
#include <array>
#include <cstdint>

namespace pc2::sim {
// What to add to a channel of a pixel: level fifteenths of the difference, towards zero. By level and difference + 31.
constexpr auto kPartOfDifference = [] {
    std::array<std::array<int8_t, 64>, 16> table{};
    for (int32_t level = 0; level < 16; ++level)
        for (int32_t d = -31; d <= 31; ++d) table[size_t(level)][size_t(d + 31)] = int8_t(d * level * (1.0 / 15));
    return table;
}();
// Added to the lights of four pixels in a row of a map, so that steps between them are not seen; by row and column.
constexpr int8_t kLightPattern[4][4] = {{0, -1, 1, -2}, {-2, 3, -3, 2}, {2, -1, 1, 0}, {-4, 3, -3, 4}};
inline uint16_t mixed(uint16_t pixel, uint16_t colour_555, int32_t level) {
    const int8_t* const part = &kPartOfDifference[size_t(level)][31];
    const int32_t red = pixel >> 11, green = pixel >> 6 & 31, blue = pixel & 31;
    return uint16_t((red + part[(colour_555 >> 10 & 31) - red]) << 11 | (green + part[(colour_555 >> 5 & 31) - green]) << 6 | (blue
        + part[(colour_555 & 31) - blue]));
}
} // namespace pc2::sim
