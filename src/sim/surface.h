#pragma once
#include "sim/changed_area.h"
#include "sim/object.h"

namespace pc2::sim {
// Colours are 16 bits: 5 red, 6 green, 5 blue. The original could also draw with 5 green bits, for displays of its time that wanted that;
// a native surface is always memory of this one kind. Files hold 5 bits of each, so the lowest bit of green is 0 almost everywhere.
constexpr uint16_t from_555(uint32_t c) { return uint16_t((c & 0x7fe0) << 1 | (c & 0x1f)); }
constexpr uint16_t to_16_bits(uint8_t red, uint8_t green, uint8_t blue) { return uint16_t((red & 0xf8) << 8 | (green & 0xf8) << 3 | blue >> 3); }
// A colour as the interface gives it: 0xBBGGRR.
constexpr uint16_t to_16_bits(uint32_t colour) { return to_16_bits(uint8_t(colour), uint8_t(colour >> 8), uint8_t(colour >> 16)); }
constexpr uint16_t to_555(uint32_t c) { return uint16_t((c >> 1 & 0x7fe0) | (c & 0x1f)); }
void convert_from_555(uint16_t* pixels, int32_t count);

// The screen as DirectDraw gives it. Only the original's code looks inside.
struct Display {
    uint32_t direct_draw, front, back, locked_back, locked_front;
};
static_assert(sizeof(Display) == 0x14);

// Pixels to draw on, and the rectangle that drawing may change. One belongs to the display, all others are its children: they draw into
// sprites and pictures.
struct Surface : Object {
    static constexpr uint32_t kBytes = 0x9c;
    struct Child { Ptr<Surface> surface; Ptr<Child> next; };
    enum class Kind : int32_t { FullScreen, Window, Foreign, Child };

    int32_t& clip_left() { return field<int32_t>(0x04); }
    int32_t& clip_right() { return field<int32_t>(0x08); }          // the first column that is not changed any more
    int32_t& clip_top() { return field<int32_t>(0x0c); }
    int32_t& clip_bottom() { return field<int32_t>(0x10); }
    int32_t& on_display() { return field<int32_t>(0x14); }
    uint8_t& six_green_bits() { return field<uint8_t>(0x18); }
    uint16_t& width() { return field<uint16_t>(0x1a); }
    uint16_t& height() { return field<uint16_t>(0x1c); }
    int32_t& row() { return field<int32_t>(0x20); }                 // distance of two rows, in pixels; in bytes for the buffer of a map's view
    int32_t& bits_per_pixel() { return field<int32_t>(0x24); }
    Ptr<uint16_t>& pixels() { return field<Ptr<uint16_t>>(0x28); }
    int32_t& locked() { return field<int32_t>(0x2c); }
    uint8_t& usable() { return field<uint8_t>(0x30); }
    uint32_t* masks() { return &field<uint32_t>(0x34); }            // [3]: blue, green, red
    Ptr<Display>& display() { return field<Ptr<Display>>(0x40); }
    uint32_t& window() { return field<uint32_t>(0x44); }
    int32_t& display_is_borrowed() { return field<int32_t>(0x48); }
    Kind& kind() { return field<Kind>(0x4c); }
    Ptr<Child>& children() { return field<Ptr<Child>>(0x50); }
    Ptr<Surface>& parent() { return field<Ptr<Surface>>(0x54); }
    int32_t& magnified() { return field<int32_t>(0x58); }           // always 1, 0, 0: a feature that the game does not use
    int32_t& magnified_x() { return field<int32_t>(0x5c); }
    int32_t& magnified_y() { return field<int32_t>(0x60); }
    Rect& bounds() { return field<Rect>(0x64); }
    int32_t& processor_has_mmx() { return field<int32_t>(0x74); }
    Rect on_window(const Rect& r) {
        return {r.left / magnified() + magnified_x(), r.top / magnified() + magnified_y(), (r.right - 1 + magnified()) / magnified() + magnified_x(),
            (r.bottom - 1 + magnified()) / magnified() + magnified_y()};
    }
    int32_t& origin_x() { return field<int32_t>(0x78); }
    int32_t& origin_y() { return field<int32_t>(0x7c); }
    int32_t& shown_page() { return field<int32_t>(0x80); }
    Rect& window_area() { return field<Rect>(0x84); }               // on the screen
    int32_t& has_clipper() { return field<int32_t>(0x94); }
    int32_t& has_pages() { return field<int32_t>(0x98); }           // the picture is drawn in memory and shown when it is complete

    Rect clip() { return {clip_left(), clip_top(), clip_right(), clip_bottom()}; }
    void set_clip(int32_t left, int32_t top, int32_t right, int32_t bottom); // the part within bounds()
    void set_clip(const Rect& r) { set_clip(r.left, r.top, r.right, r.bottom); }
    void clip_nothing();
    // Draws on this memory from now on.
    void aim_at(uint16_t* pixels, uint16_t width, uint16_t height, int32_t row_bytes, bool on_display);

    // Watched functions, see drawing_ports.h. Those with _pixels are what they do.
    void clear();                                                   // black, also outside of the clip
    void clear_pixels();
    void fill(const Rect&, uint16_t colour);
    void fill_pixels(const Rect&, uint16_t colour);
    void draw_disc(int32_t x, int32_t y, int32_t radius, uint16_t colour); // its edge, and a pattern of single pixels inside
    // From another surface to x, y.
    void copy(int32_t x, int32_t y, int32_t width, int32_t height, Surface& from, int32_t from_x, int32_t from_y);

    // The one of the screen (screen.cpp), and those children that draw on it
    void create_for_screen(uint32_t system_window);                 // all fields but the vtable
    void draw_on_screen();                                          // from now on
    void show();                                                    // the picture is complete. Watched, see drawing_ports.h
    void show_picture();                                            // what it does
    void show_part(int32_t x, int32_t y, int32_t width, int32_t height);

    // In the view of a map, whose pixels have three bytes. The lights stay as they are.
    void plot_in_view(int32_t x, int32_t y, uint16_t colour);
    void draw_line_in_view(int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint32_t first_half, uint32_t second_half); // 0xBBGGRR

    Surface* new_child();                                           // on the game's heap
    void create(Surface* parent);                                   // all fields but the vtable
    void destroy();                                                 // children go on without a parent
    void attach_display(Surface* from);                             // null: there is none any more
    void share_display(Surface& from);                              // again, after it has changed
    void share_display_with_children();
    void add_child(Surface&);
    void remove_child(Surface&);
    Kind display_kind();                                            // of the surface that belongs to the display
    void detect_mmx() { processor_has_mmx() = 1; }                  // native code does not look at it
private:
    void copy_display(Surface& from);
    void forget_display();
};
void delete_surface(Surface*);                                      // null is allowed
} // namespace pc2::sim
