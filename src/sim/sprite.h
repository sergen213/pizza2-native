#pragma once
#include "sim/image.h"
#include "sim/palette.h"

namespace pc2::sim {
struct Archives;
class Writer;

// A picture. It may be shown turned; then width and height change places.
struct Sprite : Image {
    static constexpr uint32_t kBytes = 0x50;
    Ptr<Palette>& palette() { return field<Ptr<Palette>>(0x20); }
    Ptr<Ptr<Palette>>& palettes() { return field<Ptr<Ptr<Palette>>>(0x24); } // for several; no file has them
    Ptr<uint16_t>& colours() { return field<Ptr<uint16_t>>(0x28); } // of the palette in use
    Ptr<uint8_t>& data() { return field<Ptr<uint8_t>>(0x2c); }
    Ptr<uint8_t>& turned_copy() { return field<Ptr<uint8_t>>(0x30); }
    uint8_t& palette_count() { return field<uint8_t>(0x34); }
    uint8_t& palette_in_use() { return field<uint8_t>(0x35); }
    uint8_t& turn() { return field<uint8_t>(0x36); }                // kNotTurned, or what turned_copy() is
    uint8_t& sides_exchanged() { return field<uint8_t>(0x37); }
    uint8_t& loads_late() { return field<uint8_t>(0x38); }          // the pixels are loaded when they are first needed
    uint8_t& loaded() { return field<uint8_t>(0x39); }
    Ptr<char>& file() { return field<Ptr<char>>(0x3c); }            // the rest only when it loads late
    int32_t& file_offset() { return field<int32_t>(0x40); }
    int32_t& file_bytes() { return field<int32_t>(0x44); }
    Ptr<Archives>& archives() { return field<Ptr<Archives>>(0x48); }

    static constexpr uint8_t kNotTurned = 0xff;
    bool lies_on_its_side() { return turned_copy() && sides_exchanged(); }
    Size canvas() { return lies_on_its_side() ? Size{canvas_height(), canvas_width()} : Size{canvas_width(), canvas_height()}; }
    Size picture() { return lies_on_its_side() ? Size{rows(), row_width()} : Size{row_width(), rows()}; }
    Point position() { return has_position() ? Point{left(), top()} : Point{0, 0}; }
    void set_position(int16_t x, int16_t y) { if (has_position()) { left() = x; top() = y; } }
    int32_t invisible() { return flags() & kCoverage ? 0 : key(); }
    void set_key(int32_t colour) { key() = colour; flags() |= kKeyed; }

    // ---- life. All fields but the vtable
    enum class Error : int32_t { None = 0, NoFile = 0x12d, Damaged = 0x12e };
    void create(int32_t width, int32_t height, int32_t key, int32_t bits, uint8_t flags); // to draw on; what is in it stays undefined
    Error create(Surface&, Archives&, const char* name, bool late, bool drop_file_palette);
    void destroy();
    uint8_t* pixels() { load(); return data().get(); }
    uint16_t* wide_pixels() { return reinterpret_cast<uint16_t*>(pixels()); } // of 16 bits
    void aim(Surface&);                             // draws on this sprite of 16 bits from now on
    void capture(Surface& s, int32_t x, int32_t y) { Image::capture(s, pixels(), x, y); }
    bool is_visible_at(int32_t x, int32_t y) { return pixel(pixels(), x, y, nullptr); }
    void load();
    static constexpr int32_t kInvisible = -1;       // as colour: the key
    void write(Writer&);                            // as a file

    // Watched functions, see drawing_ports.h. The second ones are what they do.
    void fill(int32_t colour);
    void fill_pixels(int32_t colour);
    // Turns by quarters clockwise; kMirrored first exchanges left and right. Only for 8-bit data without runs.
    static constexpr int32_t kQuarters = 2, kMirrored = 1;
    void turn_to(int32_t how);
    void make_turned_copy(int32_t how);
    void draw_checkered();                          // hides every second pixel of the turned copy, to show that something cannot be put there
    bool hide_every_second_pixel();

    // ---- drawing
    void draw(Surface&, int32_t x, int32_t y);
    void draw_in_view(Surface&, ChangedArea&, int32_t x, int32_t y, int32_t light);
    static constexpr int32_t kDaylight = -1;        // the light of the time of day
    void light_up(Surface&, ChangedArea&, int32_t x, int32_t y);
    void cast_shadow(Surface&, int32_t x, int32_t y); // in the view
    void darken(Surface&, int32_t x, int32_t y);    // on a surface of 8 bits, whose pixels are lights like the ones of this sprite
    // Whether the whole visible part lies on a mask of 800 x 600 bytes, where it is neither 0 nor 255.
    bool lies_on(int32_t x, int32_t y, const uint8_t* mask);
    // This sprite holds the view of a map: writes it to a surface, every pixel, or every second or fourth one.
    using Image::draw;
    using Image::draw_in_view;
    using Image::light_up;
    void compose(Surface&, ChangedArea&, const uint8_t* view, int32_t x, int32_t y, int32_t zoom);
private:
    void convert_colours();                         // from the 5 green bits of files
};
// On the game's heap
Sprite* new_sprite(Surface& display, Archives&, const char* file); // null: no such file
Sprite* load_sprite(Surface& display, Archives&, const char* file, bool& found); // an unusable sprite when it is not found
Sprite* new_sprite(int32_t width, int32_t height, int32_t key = 0, uint8_t flags = 0); // of 16 bits, to draw on
void delete_sprite(Sprite*);                        // null is allowed
} // namespace pc2::sim
