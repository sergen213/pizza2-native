#include "sim/gui_cursor.h"
#include <algorithm>
#include "sim/gui_menu.h"

namespace pc2::sim::gui {
void Cursor::create(MenuSystem& m) {
    sprite = behind = {};
    menu = &m;
    x = kKeep;
    is_shown = is_drawn = is_checkered = 0;
}
void Cursor::destroy() {
    is_shown = 0;
    drawing().destroy(behind.get());
}
void Cursor::changed_here() {
    const Size s = sprite->picture();
    menu->changed_part({x, y, s.width + x, s.height + y});
}
void Cursor::show(Sprite& s, int32_t new_dx, int32_t new_dy) {
    const Locked all(*menu->lock);
    sprite = &s;
    if (new_dx != kKeep) dx = new_dx;
    if (new_dy != kKeep) dy = new_dy;
    is_shown = 1;
    const Size size = s.picture();
    const int32_t at_x = menu->mouse_x + dx, at_y = menu->mouse_y + dy;
    menu->changed_part({at_x, at_y, at_x + size.width, at_y + size.height});
    if (is_drawn) return;
    x = at_x;
    y = at_y;
}
void Cursor::hide() {
    const Locked all(*menu->lock);
    if (is_drawn && behind) {
        const Size s = behind->picture();
        menu->changed_part({x, y, s.width + x, s.height + y});
    }
    is_shown = 0;
    sprite = {};
}
bool Cursor::erase(Context& to, Rect& place) {
    if (!behind) return false;
    if (is_drawn) {
        const Size s = behind->picture();
        if (x == kKeep) return false;
        place = {x, y, s.width + x, s.height + y};
        drawing().draw(*behind, to, x, y);
        is_drawn = 0;
    }
    if (!sprite) {
        drawing().destroy(behind.get());
        behind = {};
    }
    return true;
}
bool Cursor::draw(Context& to, const Point* mouse, Rect* changed) {
    if (!is_shown) return false;
    const Size size = sprite->picture(), old = behind ? behind->picture() : Size{0, 0};
    const Point p = sprite->position();
    const bool same_size = old.width == size.width && old.height == size.height;
    bool erases = is_drawn;
    Point at;
    if (mouse) at = {mouse->x + dx, mouse->y + dy};
    else {
        if (same_size) erases = false;
        else {
            x = menu->mouse_x + dx;
            y = menu->mouse_y + dy;
        }
        at = {x - p.x, y - p.y};
    }
    const bool erased = x != kKeep && erases;
    if (erased) {
        if (changed) *changed = {x, y, old.width + x, old.height + y};
        drawing().draw(*behind, to, x, y);
        is_drawn = 0;
    }
    x = p.x + at.x;
    y = p.y + at.y;
    if (behind && !same_size) {
        drawing().destroy(behind.get());
        behind = {};
    }
    if (!behind) behind = drawing().new_sprite(size.width, size.height, 0);
    drawing().take_from(*behind, to, x, y);
    is_drawn = 1;
    drawing().draw(*sprite, to, at.x, at.y);
    if (!changed) return true;
    const Rect now{at.x, at.y, size.width + at.x, size.height + at.y};
    *changed = !erased || changed->left == kKeep ? now : Rect{std::min(changed->left, now.left), std::min(changed->top, now.top), std::max(changed->right, now.right), std::max(changed->bottom, now.bottom)};
    return true;
}
void Cursor::turn(uint32_t eighths, bool checkered) {
    if (!sprite) return;
    const Locked all(*menu->lock);
    if (is_drawn) changed_here();
    // Turning would do nothing when it already points there; another number for the same direction makes it draw the sprite again
    // without the pattern.
    if (is_checkered && !checkered) eighths += 8;
    drawing().turn(*sprite, eighths);
    is_checkered = checkered;
    if (checkered) drawing().make_checkered(*sprite);
    if (is_drawn) changed_here();
}
} // namespace pc2::sim::gui
