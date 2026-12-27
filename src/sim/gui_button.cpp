// A button.
#include "sim/gui_button.h"
#include <algorithm>
#include "sim/host.h"

namespace pc2::sim::gui {
void Button::create(int32_t new_id, bool has_fourth_picture, int32_t new_x, int32_t new_y, Window& w, const char* file) {
    Element::create(new_id, new_x, new_y, w, Kind::Button);
    state = state_before = PressState::Up;
    held = 0;
    mode = has_fourth_picture ? PressMode::Toggle : PressMode::Push;
    for (PictureRef& p : pictures) p.sprite = {};
    PictureSeries series(file);
    for (int i = 0; i < (has_fourth_picture ? 4 : 3); ++i) series.load(menu(), pictures[i], i < 2);

    Rect all = area;                                        // of all pictures, relative to x and y
    for (int i = 0; i < 4; ++i) {
        Sprite* const s = pictures[i].sprite.get();
        if (!s) continue;
        const Point p = s->position();
        const Size size = s->picture();
        const Rect r{p.x, p.y, p.x + size.width, p.y + size.height};
        all = i == 0 ? r : Rect{std::min(all.left, r.left), std::min(all.top, r.top), std::max(all.right, r.right), std::max(all.bottom, r.bottom)};
    }
    area.left += all.left;
    area.top += all.top;
    set_size(all.right - all.left, all.bottom - all.top);
}
void Button::destroy() {
    for (PictureRef& p : pictures) if (p.sprite) menu().release_picture(p.name);
    destroy_base();
}
Sprite* Button::picture() {
    const int32_t i = int32_t(state);
    return pictures[!pictures[i].sprite && i > 1 ? i - 2 : i].sprite.get();
}
void Button::draw(Surface& to, int32_t dx, int32_t dy) {
    if (Sprite* const s = picture()) s->draw(to, x + dx, y + dy);
}
bool Button::hit(int32_t dx, int32_t dy) {
    Sprite* const s = picture();
    return s && s->is_visible_at(dx, dy);
}
uint32_t Button::message(Message m, int32_t value, uint32_t data) {
    Pressing<Button> pressing{*this};
    switch (m) {
    case Message::SetState:
        state = PressState(value);
        if (!hovered || locked) state = state == PressState::DownHover ? PressState::Down : state == PressState::UpHover ? PressState::Up : state;
        else state = state == PressState::Down ? PressState::DownHover : state == PressState::Up ? PressState::UpHover : state;
        if (state != PressState::Up) window->pressed(id);
        redraw();
        return 0;
    case Message::SetExactState:
        state = PressState(value);
        if (value) window->pressed(id);
        redraw();
        return 0;
    case Message::IsPressed: return is_down(state);
    case Message::SetMode: mode = PressMode(value); return 0;
    case Message::MouseMove: return pressing.move();
    case Message::MouseLeave: return pressing.leave();
    case Message::LeftPress: return pressing.press();
    case Message::LeftRelease: return pressing.release(pointer<Point>(data));
    case Message::RightPress: notify(Note::RightButtonDown, data); return 0;
    case Message::RightRelease: notify(Note::RightButtonUp, data); return 0;
    case Message::Cancel: return pressing.cancel();
    case Message::Locked:
        if (state == PressState::UpHover || state == PressState::DownHover) {
            state = with_hover(state, false);
            redraw();
        }
        held = 0;
        return 0;
    case Message::Unlocked:
        if (hovered && (state == PressState::Up || state == PressState::Down)) {
            state = with_hover(state, true);
            redraw();
        }
        return 0;
    case Message::Click: return pressing.click();
    case Message::Repeat: notify(Note::Button, 1); return 0;
    case Message::GetPictures: return address_of(pictures);
    default: return 0;
    }
}
} // namespace pc2::sim::gui
