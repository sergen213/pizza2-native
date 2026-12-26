#pragma once
#include "sim/gui_press.h"

namespace pc2::sim::gui {
// A button made of pictures: up, down, up under the mouse, down under the mouse. The last two may be missing.
struct Button : Element {
    PictureRef pictures[4];                                 // by PressState
    PressState state, state_before;
    PressMode mode;
    int32_t held;                                           // the mouse button went down here
    static constexpr bool kCanBeLocked = true, kStopsWhenBack = true;
    static bool is_toggle(PressMode m) { return m != PressMode::Push && m != PressMode::Repeat; }

    void create(int32_t id, bool has_fourth_picture, int32_t x, int32_t y, Window&, const char* file);
    void destroy();
    void draw(Surface&, int32_t dx, int32_t dy);
    uint32_t message(Message, int32_t value, uint32_t data);
    bool hit(int32_t dx, int32_t dy);
private:
    Sprite* picture();
};
static_assert(sizeof(Button) == 0x174);
} // namespace pc2::sim::gui
