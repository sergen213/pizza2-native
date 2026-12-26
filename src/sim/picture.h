#pragma once
#include "sim/image.h"
#include "sim/palette.h"

namespace pc2::sim {
struct Archives;
class Writer;

// A full picture without anything invisible, such as the background of a page.
struct Picture : Object {
    static constexpr uint32_t kBytes = 0x11c, kNameBytes = 256;
    int32_t& width() { return field<int32_t>(0x04); }
    int32_t& height() { return field<int32_t>(0x08); }
    int32_t& data_bytes() { return field<int32_t>(0x0c); }
    uint8_t& bits_per_pixel() { return field<uint8_t>(0x10); }
    uint8_t& bytes_per_pixel() { return field<uint8_t>(0x11); }     // of the file; it stays when the picture is converted
    Ptr<Palette>& palette() { return field<Ptr<Palette>>(0x14); }   // for 8 bits
    Ptr<uint8_t>& data() { return field<Ptr<uint8_t>>(0x18); }
    char* name() { return &field<char>(0x1c); }

    void create(int32_t width, int32_t height, int32_t kind);       // bytes for a pixel, or bits
    bool create(Surface&, Archives&, const char* name);             // TGA or PCX; false: the file is missing or of another kind
    void destroy();

    void convert_to_16_bits();
    void clear();
    void aim(Surface&);                                             // draws on this picture from now on
    static constexpr int32_t kAll = -9999;
    // The part from_x, from_y to x, y. When the clip hides columns or rows, the hidden ones are also taken for the beginning of the part.
    // Watched, see drawing_ports.h; draw_pixels() is what it does.
    void draw(Surface&, int32_t x, int32_t y, int32_t width, int32_t height, int32_t from_x, int32_t from_y);
    void draw(Surface& s, int32_t x, int32_t y) { draw(s, x, y, kAll, kAll, 0, 0); }
    void draw_pixels(Surface&, int32_t x, int32_t y, int32_t width, int32_t height, int32_t from_x, int32_t from_y);
    // The ground of a city, in the view of a map (view_pixels.cpp).
    void draw_ground(Surface&, ChangedArea&, int32_t from_x, int32_t from_y, int32_t x, int32_t y, uint8_t light);
    bool capture(Surface&, int32_t x, int32_t y);                   // takes what the surface shows there. False: nothing of it. Watched
    bool capture_pixels(Surface&, int32_t x, int32_t y);            // what it does
    void write_tga(Writer&, bool runs);
private:
    bool read_tga(Surface&, Archives&);
    bool read_pcx(Surface&, Archives&);
    void allocate();
    uint8_t* line(int32_t y) { return data().get() + y * width() * bytes_per_pixel(); }
};
// On the game's heap
Picture* new_picture(Surface& display, Archives&, const char* file); // null: no such file
Picture* new_picture(int32_t width, int32_t height, int32_t kind);  // to draw on; kind as in Picture::create()
void delete_picture(Picture*);                                      // null is allowed
} // namespace pc2::sim
