// The surface that belongs to the screen. All others are its children (surface.cpp).
#include "sim/screen.h"
#include <algorithm>
#include "sim/drawing_ports.h"
#include "sim/host.h"
#include "sim/surface.h"

namespace pc2::sim {
namespace { ScreenHost* g_host = nullptr; }
void set_screen_host(ScreenHost& h) { g_host = &h; }
ScreenHost& screen_host() { return *g_host; }

void Surface::create_for_screen(uint32_t system_window) {
    const ScreenHost::Picture p = screen_host().picture();
    display() = static_cast<Display*>(host().allocate(sizeof(Display)));
    *display() = {};
    window() = system_window;
    kind() = Kind::FullScreen;
    detect_mmx();
    six_green_bits() = 1;
    bits_per_pixel() = 16;
    masks()[0] = 0x001f;
    masks()[1] = 0x07e0;
    masks()[2] = 0xf800;
    on_display() = locked() = display_is_borrowed() = 0;
    children() = nullptr;
    parent() = nullptr;
    magnified() = 1;
    magnified_x() = magnified_y() = origin_x() = origin_y() = 0;
    shown_page() = 1;
    window_area() = {};
    has_clipper() = 0;
    width() = uint16_t(p.width);
    height() = uint16_t(p.height);
    bounds() = {0, 0, p.width, p.height};
    clip_nothing();
    has_pages() = 1;
    usable() = 1;
}
void Surface::draw_on_screen() {
    const ScreenHost::Picture p = screen_host().picture();
    width() = uint16_t(p.width);
    height() = uint16_t(p.height);
    row() = p.row_bytes >> 1;
    pixels() = p.pixels + origin_y() * row() + origin_x();
    clip_nothing();
    bounds() = {0, 0, p.width, p.height};
    on_display() = 1;
}
void Surface::show() { drawing_ports().show(*this); }
void Surface::show_picture() {
    screen_host().show();
    shown_page() ^= 1;
}
void Surface::show_part(int32_t x, int32_t y, int32_t part_width, int32_t part_height) {
    const Rect part{std::max(x, 0), std::max(y, 0), std::min<int32_t>(x + part_width, width()), std::min<int32_t>(y + part_height, height())};
    if (part.left < part.right && part.top < part.bottom) screen_host().show(part);
}
} // namespace pc2::sim
