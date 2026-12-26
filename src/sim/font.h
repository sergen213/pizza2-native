#pragma once
#include "sim/image.h"
#include "sim/object.h"

namespace pc2::sim {
struct Archives;
struct Surface;

// Letters of one size, and the place where the next one is drawn.
struct Font : Object {
    static constexpr uint32_t kBytes = 0x9c8;
    static constexpr int32_t kLetters = 224;        // from the space on; also the size of the tables
    static constexpr uint8_t kFirst = ' ';
    uint8_t* widths() { return &field<uint8_t>(0x000); }            // in half pixels
    uint8_t* heights() { return &field<uint8_t>(0x0e0); }
    uint8_t* advances() { return &field<uint8_t>(0x1c0); }          // to the next letter
    uint8_t* lefts() { return &field<uint8_t>(0x2a0); }             // from the pen to the pixels
    uint8_t* tops() { return &field<uint8_t>(0x380); }
    Ptr<uint8_t>* data() { return &field<Ptr<uint8_t>>(0x460); }    // one block of memory
    int16_t* data_bytes() { return &field<int16_t>(0x7e0); }
    int32_t& x() { return field<int32_t>(0x9a0); }                  // the pen
    int32_t& y() { return field<int32_t>(0x9a4); }
    int32_t& line_x() { return field<int32_t>(0x9a8); }             // where lines begin
    int32_t& line_y() { return field<int32_t>(0x9ac); }
    int32_t& line_height() { return field<int32_t>(0x9b0); }
    int32_t& baseline() { return field<int32_t>(0x9b4); }           // below the top of a line
    uint32_t& colour() { return field<uint32_t>(0x9b8); }           // 0xBBGGRR
    int32_t& part_x() { return field<int32_t>(0x9bc); }             // where the last line of a text began
    int32_t& part_y() { return field<int32_t>(0x9c0); }
    enum class Align : int32_t { Left, Right, Middle };
    Align& align() { return field<Align>(0x9c4); }

    bool create(Archives&, const char* file);
    void destroy();

    void set_place(int32_t x, int32_t top, Align);  // the upper left corner of the first line, or its upper right corner or middle
    Point pen() { return {x(), y()}; }
    void set_pen(Point p) { x() = p.x; y() = p.y; }
    void set_place_on_baseline(int32_t x, int32_t y, Align how) { set_place(x, y - baseline(), how); }

    int32_t advance(uint8_t letter) { return advances()[has(letter) ? letter - kFirst : 0]; } // unknown letters are as wide as a space
    int32_t width_of(uint8_t letter) { return has(letter) ? advances()[letter - kFirst] : 0; }
    int32_t first_width();                          // of the first letter that exists
    int32_t width(const char* text);
    int32_t width(const char* text, int32_t from, int32_t to); // ends earlier when the text does
    void break_lines(char* text, int32_t width);    // writes line ends in the place of spaces

    void draw(Surface&, const char* text);
    void draw(Surface&, char letter);
    void draw_pixels(Surface&, const uint8_t* data, int32_t half_pixels, int32_t height, int32_t left, int32_t top);
private:
    bool has(uint8_t letter) { return letter >= kFirst && data()[letter - kFirst]; }
};
Font* new_font(Archives&, const char* file);         // on the game's heap; null: no such file
void delete_font(Font*);                            // null is allowed
} // namespace pc2::sim
