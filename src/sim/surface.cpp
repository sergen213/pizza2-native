// A piece of memory or of the screen that is drawn on.
#include "sim/surface.h"
#include <algorithm>
#include <cstring>
#include <mutex>
#include <utility>
#include "sim/drawing_ports.h"
#include "sim/host.h"

namespace pc2::sim {
void convert_from_555(uint16_t* pixels, int32_t count) {
    for (int32_t i = 0; i < count; ++i) pixels[i] = uint16_t((pixels[i] & 0xffe0) << 1 | (pixels[i] & 0x1f));
}

// ---- what is drawn on ------------------------------------------------------------------------------------------
void Surface::set_clip(int32_t left, int32_t top, int32_t right, int32_t bottom) {
    clip_left() = std::max(left, bounds().left);
    clip_top() = std::max(top, bounds().top);
    clip_right() = std::min(right, bounds().right);
    clip_bottom() = std::min(bottom, bounds().bottom);
}
void Surface::clip_nothing() {
    clip_left() = clip_top() = 0;
    clip_right() = width();
    clip_bottom() = height();
}
void Surface::aim_at(uint16_t* new_pixels, uint16_t new_width, uint16_t new_height, int32_t row_bytes, bool is_display) {
    locked() = 0;
    pixels() = new_pixels;
    width() = new_width;
    height() = new_height;
    clip_nothing();
    row() = row_bytes >> 1;
    on_display() = is_display;
    bounds() = {0, 0, new_width, new_height};
}

// ---- drawing ---------------------------------------------------------------------------------------------------
void Surface::clear() { drawing_ports().clear(*this); }
void Surface::clear_pixels() {
    if (!pixels()) return;
    for (int32_t y = 0; y < height(); ++y) std::memset(pixels().get() + y * row(), 0, size_t(width()) * sizeof(uint16_t));
}
void Surface::fill(const Rect& r, uint16_t colour) { drawing_ports().fill(*this, r, colour); }
void Surface::fill_pixels(const Rect& r, uint16_t colour) {
    const int32_t left = std::max(r.left, clip_left()), right = std::min(r.right, clip_right());
    const int32_t top = std::max(r.top, clip_top()), bottom = std::min(r.bottom, clip_bottom());
    if (left >= right) return;
    for (int32_t y = top; y < bottom; ++y) std::fill(pixels().get() + y * row() + left, pixels().get() + y * row() + right, colour);
}
void Surface::copy(int32_t x, int32_t y, int32_t copied_width, int32_t copied_height, Surface& from, int32_t from_x, int32_t from_y) {
    const int32_t dx = x - from_x, dy = y - from_y; // from a place in the source to its place here
    const int32_t left = std::max({x, from.clip_left() + dx, clip_left()}), right = std::min({x + copied_width, from.clip_right() + dx, clip_right()});
    const int32_t top = std::max({y, from.clip_top() + dy, clip_top()}), bottom = std::min({y + copied_height, from.clip_bottom() + dy, clip_bottom()});
    if (left >= right) return;
    for (int32_t line = top; line < bottom; ++line)
        std::memmove(pixels().get() + line * row() + left, from.pixels().get() + (line - dy) * from.row() + left - dx, size_t(right - left) * sizeof(uint16_t));
}

// ---- parents and children --------------------------------------------------------------------------------------
void Surface::copy_display(Surface& from) {
    window() = from.window();
    const Display& d = *from.display();
    *display() = {d.direct_draw, d.front, d.back, d.back, d.front};
    six_green_bits() = from.six_green_bits();
    bits_per_pixel() = from.bits_per_pixel();
    std::copy_n(from.masks(), 3, masks());
    display_is_borrowed() = 1;
    parent() = &from;
    processor_has_mmx() = from.processor_has_mmx();
    window_area() = from.window_area();
    has_clipper() = from.has_clipper();
}
void Surface::forget_display() {
    *display() = {};
    width() = uint16_t(drawing_ports().screen().width);
    height() = uint16_t(drawing_ports().screen().height);
    display_is_borrowed() = 0;
    detect_mmx();
    window_area() = {};
    has_clipper() = 0;
}
void Surface::attach_display(Surface* from) {
    locked() = 0;
    if (from) {
        copy_display(*from);
        width() = from->width();
        height() = from->height();
    } else forget_display();
    clip_nothing();
    bounds() = {0, 0, width(), height()};
    magnified_x() = magnified_y() = 0;
    magnified() = 1;
}
void Surface::share_display(Surface& from) {
    usable() = 0;
    locked() = 0;
    copy_display(from);
    usable() = from.usable();
}
void Surface::share_display_with_children() {
    for (Child* c = children().get(); c; c = c->next.get()) c->surface->share_display(*this);
}
void Surface::create(Surface* new_parent) {
    display() = static_cast<Display*>(host().allocate(sizeof(Display)));
    *display() = {};
    usable() = 0;
    origin_x() = origin_y() = 0;
    on_display() = 0;
    parent() = new_parent;
    kind() = Kind::Child;
    children() = nullptr;
    shown_page() = 1;
    attach_display(new_parent);
    if (new_parent) new_parent->add_child(*this);
    usable() = 1;
}
// Of all lists of children. The windows and the map get their surfaces on different threads; the original does this without a lock.
static std::mutex g_children;
void Surface::destroy() {
    usable() = 0;
    std::unique_lock lock(g_children);
    for (Child* c = children().get(); c;) {
        c->surface->parent() = nullptr;
        host().release(std::exchange(c, c->next.get()));
    }
    children() = nullptr;
    lock.unlock();
    if (parent()) parent()->remove_child(*this);
    host().release(display().get());
    display() = nullptr;
}
Surface* Surface::new_child() {
    auto* const child = static_cast<Surface*>(host().allocate(kBytes));
    child->vtable() = host().vtable(Class::Surface);
    child->create(this);
    return child;
}
void delete_surface(Surface* s) {
    if (!s) return;
    s->destroy();
    host().release(s);
}
void Surface::add_child(Surface& s) {
    auto* const c = static_cast<Child*>(host().allocate(sizeof(Child)));
    const std::lock_guard lock(g_children);
    *c = {&s, children()};
    children() = c;
}
void Surface::remove_child(Surface& s) {
    const std::lock_guard lock(g_children);
    for (Ptr<Child>* link = &children(); *link; link = &(*link)->next) {
        Child* const c = link->get();
        if (c->surface.get() != &s) continue;
        *link = c->next;
        host().release(c);
        return;
    }
}
Surface::Kind Surface::display_kind() {
    Surface* s = this;
    while (s->kind() == Kind::Child) s = s->parent().get();
    return s->kind();
}
} // namespace pc2::sim
