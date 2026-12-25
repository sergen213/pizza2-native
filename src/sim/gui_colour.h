#pragma once
#include <algorithm>
#include "sim/gui_ports.h"
#include "sim/rounding.h"

namespace pc2::sim::gui {
// A colour that changes in small steps, with a pattern that hides the few colours of 16-bit pixels.
struct Shade {
    double blue, green, red;
    static Shade of(Colour c) { return {double(c >> 16 & 0xff), double(c >> 8 & 0xff), double(c & 0xff)}; }
    Shade operator+(const Shade& o) const { return {blue + o.blue, green + o.green, red + o.red}; }
    Shade operator-(const Shade& o) const { return {blue - o.blue, green - o.green, red - o.red}; }
    Shade operator*(double f) const { return {blue * f, green * f, red * f}; }
    Shade operator/(double f) const { return {blue / f, green / f, red / f}; }
    Pixel pixel(int32_t column, int32_t row) const {
        constexpr int8_t kPattern[4][4] = {{0, -2, 1, -1}, {-2, 2, -3, 3}, {2, 0, 1, -1}, {-4, 4, -3, 3}};
        const int32_t more = kPattern[row & 3][column & 3];
        const auto part = [more](double v) { return Colour(std::clamp(truncate(v) + more, 0, 255)); };
        return drawing().pixel(drawing().screen(), part(blue) << 16 | part(green) << 8 | part(red));
    }
};
} // namespace pc2::sim::gui
