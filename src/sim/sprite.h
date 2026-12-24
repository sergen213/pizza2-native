#pragma once
#include "sim/object.h"

namespace pc2::sim {
struct Size { int32_t width, height; };
struct Point { int32_t x, y; };

// A picture. It may be shown turned; then width and height change places.
struct Sprite : Object {
    uint8_t& flags() { return field<uint8_t>(0x04); }
    uint8_t& bits_per_pixel() { return field<uint8_t>(0x05); }
    int16_t& row_bytes() { return field<int16_t>(0x06); }
    int16_t& rows() { return field<int16_t>(0x08); }
    int16_t& left() { return field<int16_t>(0x0a); }        // of the picture on its canvas
    int16_t& top() { return field<int16_t>(0x0c); }
    uint16_t& canvas_width() { return field<uint16_t>(0x12); }
    uint16_t& canvas_height() { return field<uint16_t>(0x14); }
    Ptr<uint8_t>& turned_copy() { return field<Ptr<uint8_t>>(0x30); }
    uint8_t& sides_exchanged() { return field<uint8_t>(0x37); }

    static constexpr uint8_t kHasPosition = 4;
    bool lies_on_its_side() { return turned_copy() && sides_exchanged(); }
    Size canvas() { return lies_on_its_side() ? Size{canvas_height(), canvas_width()} : Size{canvas_width(), canvas_height()}; }
    Size picture() {
        const int32_t width = bits_per_pixel() >= 15 ? row_bytes() >> 1 : row_bytes();
        return lies_on_its_side() ? Size{rows(), width} : Size{width, rows()};
    }
    Point position() { return flags() & kHasPosition ? Point{left(), top()} : Point{0, 0}; }
};
} // namespace pc2::sim
