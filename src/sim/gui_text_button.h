#pragma once
#include "sim/gui_press.h"

namespace pc2::sim::gui {
// A button with a text on it. Its picture has two ends and a middle that is repeated to the width of the text.
struct TextButton : Element {
    enum Part { Left, Middle, Right, Parts };
    Ptr<Font> font;                                         // may be missing
    Ptr<char> text;
    PictureRef pictures[4][Parts];                          // by PressState; toggling buttons have only three states
    Colour colour, hover_colour, active_colour;
    int32_t text_offset;
    int32_t text_x, text_y;                                 // within the button
    int32_t text_width;                                     // of the middle
    PressMode mode;
    int32_t held;
    int16_t width, height;                                  // the wanted ones; width 0: as the text
    int16_t unused_3b4, unused_text_offset;                 // width to unused_vertical have the form of a Format; the button only takes the others from it
    int32_t align;
    int32_t unused_vertical;
    PressState state, state_before;
    static constexpr bool kCanBeLocked = false, kStopsWhenBack = false;
    static bool is_toggle(PressMode m) { return m == PressMode::Toggle; }

    void create(int32_t id, int32_t x, int32_t y, const char* font_file, const char* text, const char* picture_file, bool toggles, Window&);
    void destroy();
    void draw(Surface&, int32_t dx, int32_t dy);
    uint32_t message(Message, int32_t value, uint32_t data);
private:
    int32_t states() const { return mode == PressMode::Toggle ? 4 : 3; }
    void set_text(const char*);
    void lay_out();
    void draw_text(Surface&, int32_t x, int32_t y, Colour);
};
static_assert(sizeof(TextButton) == 0x3c8);
} // namespace pc2::sim::gui
