#pragma once
#include "sim/changed_area.h"
#include "sim/object.h"

namespace pc2::sim {
struct Surface;
struct Size { int32_t width, height; };
struct Point { int32_t x, y; };

// How the pixels of a picture are stored. Sprites have one of these, and animations use one for the frame they draw.
//   plain          one unit for every pixel: a colour, or an index into 256 colours
//   kRuns          as above, but a run of invisible pixels is the unit key and then their number
//   kCoverage      two units for every pixel: how much it covers (0 to 60, in steps of 4) and its colour, of 5 bits each. Coverage 0 is a
//                  run, as above
// A run never goes on in the next row.
struct Image : Object {
    uint8_t& flags() { return field<uint8_t>(0x04); }
    uint8_t& bits_per_pixel() { return field<uint8_t>(0x05); }      // 8 or 16
    int16_t& row_bytes() { return field<int16_t>(0x06); }           // two for every pixel of 16 bits
    int16_t& rows() { return field<int16_t>(0x08); }
    int16_t& left() { return field<int16_t>(0x0a); }                // of the picture on its canvas
    int16_t& top() { return field<int16_t>(0x0c); }
    int16_t& source_x() { return field<int16_t>(0x0e); }            // not used by the game
    int16_t& source_y() { return field<int16_t>(0x10); }
    uint16_t& canvas_width() { return field<uint16_t>(0x12); }
    uint16_t& canvas_height() { return field<uint16_t>(0x14); }
    int32_t& data_bytes() { return field<int32_t>(0x18); }
    int32_t& key() { return field<int32_t>(0x1c); }                 // the invisible colour or index

    static constexpr uint8_t kRuns = 1, kKeyed = 2, kHasPosition = 4, kCoverage = 0x10; // flags
    static constexpr uint8_t kOpaque = 60;                          // coverage
    bool has_position() { return flags() & kHasPosition; }
    bool is_wide() { return bits_per_pixel() > 8; }
    int32_t row_width() { return is_wide() ? row_bytes() >> 1 : row_bytes(); }

    // Draws data at x, y. colours is for 8-bit data only. The size is given because a turned copy may have width and height exchanged.
    void draw(Surface&, const uint8_t* data, const uint16_t* colours, int32_t x, int32_t y, int32_t width_bytes, int32_t height);
    // The colour of data at x, y, or its coverage. False where nothing is visible.
    bool pixel(const uint8_t* data, int32_t x, int32_t y, uint32_t* value);
    // Copies what is on the surface at x, y, to put it back later. Only for plain 16-bit data.
    void capture(Surface&, uint8_t* data, int32_t x, int32_t y);

    // ---- the view of a map (view_pixels.cpp): a colour and a light for every pixel, on a surface whose rows are measured in bytes
    // Colour, and a light instead of the one before. Only within the changed area.
    void draw_in_view(Surface&, ChangedArea&, const uint8_t* data, const uint16_t* colours, int32_t x, int32_t y, uint8_t light);
    void light_up(Surface&, ChangedArea&, const uint8_t* data, int32_t x, int32_t y); // the pixels are lights; the brighter one counts
    // Ways to draw people, who are seen as an outline where something hides them. Not limited to the changed area.
    enum class Figure : int32_t {
        Shadow = -2,                                // the pixels are lights; the darker one counts. Not on marks
        Plain = -1,
        Mark = 0,                                   // marks the place, before what is in front is drawn
        Outline = 1,                                // of the part whose marks are gone, in one colour
        InMarks = 2,                                // where marks are left
    };
    static constexpr uint16_t kMark = 0xffff;
    void draw_figure(Surface&, const uint8_t* data, const uint16_t* colours, int32_t x, int32_t y, Figure, uint16_t outline);
};

} // namespace pc2::sim
