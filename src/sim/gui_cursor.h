#pragma once
#include "sim/gui_ports.h"

namespace pc2::sim::gui {
// A sprite that hangs on the mouse, such as an ingredient on its way to the pizza. The arrow itself belongs to the system.
struct Cursor {
    static constexpr int32_t kKeep = -9999;                 // as offset; also as x: not drawn yet
    Ptr<Sprite> sprite;                                     // belongs to the menu system
    Ptr<Sprite> behind;                                     // what the sprite covers on the screen
    Ptr<MenuSystem> menu;
    int32_t x, y;
    int32_t is_shown, is_drawn;
    int32_t dx, dy;                                         // from the mouse
    int32_t is_checkered;

    void create(MenuSystem&);
    void destroy();
    void show(Sprite&, int32_t dx, int32_t dy);
    void hide();
    bool erase(Context&, Rect& place);
    bool draw(Context&, const Point* mouse, Rect* changed); // without a mouse: where the menu system knows it
    void turn(uint32_t eighths, bool checkered);
    uint32_t turned() const { return sprite ? sprite->field<uint8_t>(0x36) < 8 ? sprite->field<uint8_t>(0x36) : 0 : 0; }
private:
    void changed_here();
};
static_assert(sizeof(Cursor) == 0x28);
} // namespace pc2::sim::gui
