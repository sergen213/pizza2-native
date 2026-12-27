// Windows: how they begin and end, what lies behind their elements, and drawing. The elements themselves: gui_window_elements.cpp.
#include "sim/gui_window.h"
#include <algorithm>
#include "sim/gui_colour.h"
#include "sim/gui_menu.h"
#include "sim/host.h"
#include "sim/picture.h"

namespace pc2::sim::gui {
void Window::begin(MenuSystem& m, Surface& screen, uint32_t new_handler) {
    vtable = ports().window_vtable();
    groups.create();
    hotkeys.create();
    number = 0;
    changed = {kNoWhere, 0, 0, 0};
    handler = new_handler;
    shown = 0;
    composed = {};
    background.name[0] = 0;
    background.sprite = unused_tile_overlay.sprite = {};
    context = screen.new_child();
    changed_all = is_filled = 1;
    by_id = in_order = {};
    count = room = 0;
    file = {};
    for (Colour& c : colours) c = kNoColour;
    colour_count = 0;
    border[0] = {};
    menu = &m;
    image = {};
    image_is_copy = unused_keeps_area = unused_2bc = 0;
    Tiles& tiles = unused_tiles;
    tiles.places = tiles.pictures = 0;
    tiles.changed = 1;
    tiles.is_on = tiles.is_being_drawn = tiles.place_count = tiles.picture_count = 0;
    tiles.file[0] = 0;
    unused_draw_after = unused_draw_before = unused_new_ids = 0;
    end_function = 0;
    has_timer = 0;
}
void Window::finish(int32_t x, int32_t y, int32_t width, int32_t height) {
    for (Colour& c : colours) {
        if (c == kNoColour) continue;
        ++colour_count;
        if ((c & 0xff) < 8 && (c >> 16 & 0xff) < 8 && (c >> 8 & 0xff) >= 0xf8) c = 0xf700; // full green would be transparent
    }
    if (border[0]) {
        composed = new_sprite(width, height);
        composed->aim(*context);
        compose();
    }
    inside = area = {x, y, x + width, y + height};
}
void Window::create_plain(MenuSystem& m, Surface& screen, const Rect& place, uint32_t new_handler) {
    wanted = place;
    begin(m, screen, new_handler);
    colours[0] = 0;
    finish(place.left, place.top, place.right, place.bottom);
}
void Window::create_box(MenuSystem& m, Surface& screen, const Rect& place, uint32_t new_handler, std::span<const Ptr<Sprite>, BorderParts> parts,
    std::span<const Colour, 4> new_colours) {
    wanted = place;
    begin(m, screen, new_handler);
    std::ranges::copy(new_colours, colours);
    std::ranges::copy(parts, border);
    const int32_t left = border[Left]->canvas().width, top = border[Top]->canvas().height, right = border[Right]->canvas().width,
        bottom = border[Bottom]->canvas().height;
    finish(place.left, place.top, left + right + place.right, top + bottom + place.bottom);
    inside = {area.left + left, area.top + top, area.right - right, area.bottom - bottom};
    unused_2c4 = 0;
}
void Window::create_with_sprite(MenuSystem& m, Surface& screen, const char* sprite_file, int32_t x, int32_t y, uint32_t new_handler) {
    wanted = {x, y, 0, 0};
    begin(m, screen, new_handler);
    m.load_picture(sprite_file, true, background);
    const Size size = background.sprite->picture();
    finish(x, y, size.width, size.height);
    file = copy_text(sprite_file);
}
void Window::create_with_image(MenuSystem& m, Surface& screen, const char* image_file, uint32_t new_handler) {
    wanted = {};
    begin(m, screen, new_handler);
    image = new_picture(screen, *menu->archives, image_file);
    if (image) {
        image->convert_to_16_bits();
        finish(0, 0, image->width(), image->height());
    } else {
        ports().report("Unable to load requester background picture (%s) !", image_file);
        finish(0, 0, 320, 200);
    }
    file = copy_text(image_file);
}
void Window::destroy() {
    vtable = ports().window_vtable();
    if (end_function) ports().call(end_function, {end_argument});
    for (int32_t i = 0; i < hotkeys.count; ++i) host().release(pointer<Hotkey>(hotkeys.at(i)));
    hotkeys.clear();
    remove_groups();
    for (int32_t i = 0; i < count; ++i) delete_element(by_id[i].element.get());
    if (by_id) host().release(by_id.get());
    if (in_order) host().release(in_order.get());
    if (background.sprite) {
        if (background.name[0]) menu->release_picture(background.name);
        else delete_sprite(background.sprite.get());
    }
    delete_picture(image.get());
    delete_sprite(composed.get());
    delete_surface(context.get());
    if (file) host().release(file.get());
    hotkeys.destroy();
    groups.destroy();
}
// Other threads send windows of the game news, and can hold the address of one that is closed at the same moment.
void delete_window(Window* w) {
    if (!w) return;
    w->destroy();
    host().release_later(w);
}

// ---- the background of boxes -------------------------------------------------------------------------------------
// Every corner has a colour; between them they change. When only the first two are given they stand in the upper left and
// lower right corner, and the others follow.
void Window::fill_with_colours() {
    const Size s = composed->picture();
    if (colours[1] == kNoColour) colours[1] = colours[0];
    if (colours[1] != kNoColour && (colours[2] == kNoColour || colours[3] == kNoColour)) {
        colour_count = 4;
        const auto between = [&](int32_t part) {
            const auto channel = [&](int shift) {
                const auto from = int32_t(colours[0] >> shift & 0xff), to = int32_t(colours[1] >> shift & 0xff);
                return Colour(from + (to - from) * part / (s.width + s.height)) << shift;
            };
            return channel(0) + channel(8) + channel(16);
        };
        if (colours[2] == kNoColour) colours[2] = between(s.width);
        if (colours[3] == kNoColour) colours[3] = between(s.height);
    }
    Pixel* pixel = composed->wide_pixels();
    Shade left = Shade::of(colours[0]), right = Shade::of(colours[2]);
    const Shade left_change = (Shade::of(colours[3]) - left) / s.height, right_change = (Shade::of(colours[1]) - right) / s.height;
    for (int32_t row = 0; row < s.height; ++row, left = left + left_change, right = right + right_change) {
        const Shade change = (right - left) / s.width;
        Shade colour = left;
        for (int32_t column = 0; column < s.width; ++column, colour = colour + change) *pixel++ = colour.pixel(column, row);
    }
}
void Window::compose() {
    if (colour_count == 1) composed->fill(to_16_bits(colours[0]));
    else fill_with_colours();
    const Size size = composed->picture(), corner = border[TopLeft]->canvas(), side = border[Top]->canvas();
    const auto draw = [&](Border part, int32_t x, int32_t y) { border[part]->draw(*context, x, y); };
    for (int32_t x = corner.width; x < size.width - 2 * side.width; x += side.width) {
        draw(Top, x, 0);
        draw(Bottom, x, size.height - side.height);
    }
    for (int32_t y = corner.height; y < size.height - 2 * side.height; y += side.height) {
        draw(Left, 0, y);
        draw(Right, size.width - side.width, y);
    }
    draw(TopLeft, 0, 0);
    draw(TopRight, size.width - corner.width, 0);
    draw(BottomLeft, 0, size.height - corner.height);
    draw(BottomRight, size.width - corner.width, size.height - corner.height);
    composed->set_key(to_16_bits(0xff00));
}

// ---- drawing ---------------------------------------------------------------------------------------------------------
static Rect common(const Rect& a, const Rect& b) {
    return {std::max(a.left, b.left), std::max(a.top, b.top), std::min(a.right, b.right), std::min(a.bottom, b.bottom)};
}
void Window::draw_background(Surface& to, const Rect& part) {
    to.set_clip(part);
    if (composed) composed->draw(to, area.left, area.top);
    else if (background.sprite) {
        const Point p = background.sprite->position();
        ports().draw_background(*background.sprite, to, area.left - p.x, area.top - p.y);
    } else if (image) ports().draw_background(*image, to, area.left, area.top);
    else if (const int32_t width = area.right - area.left, height = area.bottom - area.top; width > 0 && height > 0) {
        constexpr int32_t kTwoBytes = 2;
        image = new_picture(width, height, kTwoBytes);      // without a background it keeps what lies behind it
        image->capture(to, area.left, area.top);
        image_is_copy = 1;
    }
}
void Window::draw(Surface& to) {
    draw_background(to, changed_all ? area : changed);
    to.set_clip(changed_all ? inside : common(changed, inside));
    for (int32_t i = 0; i < count; ++i)
        if (Element* const e = in_order[i].element.get(); e && e->visible) e->draw(to, inside.left, inside.top);
    changed_all = 0;
    changed.left = kNoWhere;
}
void Window::redraw(const Rect& part, bool from_inside) {
    const int32_t dx = from_inside ? inside.left : 0, dy = from_inside ? inside.top : 0;
    const Rect r = common({part.left + dx, part.top + dy, part.right + dx, part.bottom + dy}, area);
    if (r.right <= r.left || r.bottom <= r.top) return;
    changed = changed.left == kNoWhere ? r : Rect{std::min(changed.left, r.left), std::min(changed.top, r.top), std::max(changed.right, r.right),
        std::max(changed.bottom, r.bottom)};
}
Rect Window::changed_area() const { return changed_all ? area : changed.left == kNoWhere ? Rect{} : changed; }
void Window::forget_copy() {
    if (!image_is_copy) return;
    image_is_copy = 0;
    delete_picture(image.get());
    image = {};
}
void Window::set_shown(int32_t now) {
    if (shown == now) return;
    shown = now;
    menu->mouse_is_here();
    notify(kNoElement, shown ? Note::WindowShow : Note::WindowHide);
}
void Window::tick(uint32_t ms) {
    if (!has_timer) return;
    timer_left -= int32_t(ms);
    if (timer_left >= 0) return;
    notify(kNoElement, Note::Timer);
    timer_left += timer_ms;
}
void Window::notify(int32_t id, Note note, uint32_t value) { if (handler) menu->post(handler, address_of(this), id, note, value); }
} // namespace pc2::sim::gui
