#pragma once
#include "sim/gui_ports.h"

namespace pc2::sim::gui {
// The box with a hint that appears when the mouse rests.
struct Tooltip {
    uint32_t vtable;
    int32_t width, height;
    int32_t x, y;
    int32_t is_shown;
    Ptr<Font> font;                                         // without one there are no hints
    Ptr<Context> context;                                   // draws on sprite
    Ptr<Sprite> sprite;
    Colour text_colour, background, border;
    Ptr<char> text;                                         // its lines, each ends with a 0
    int32_t lines;
    Ptr<MenuSystem> menu;
    int32_t has_changed;

    void create(Context& parent, MenuSystem&);
    void destroy();
    void show(int32_t x, int32_t y, Size screen, const char* text);
    void hide();
    void draw(Context&);
    void set_font(const char* file);
    Rect area() const { return {x, y, width + x, height + y}; }
};
static_assert(sizeof(Tooltip) == 0x40);
} // namespace pc2::sim::gui
