// What all elements of windows have in common.
#include "sim/gui_element.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <type_traits>
#include "sim/gui_button.h"
#include "sim/gui_canvas.h"
#include "sim/gui_input.h"
#include "sim/gui_menu.h"
#include "sim/gui_picture.h"
#include "sim/gui_slider.h"
#include "sim/gui_text.h"
#include "sim/gui_text_button.h"
#include "sim/gui_window.h"
#include "sim/host.h"

namespace pc2::sim::gui {
namespace {
Ports* g_ports;
// Calls f with the element as what it is.
template <class F> decltype(auto) as_its_kind(Element& e, F f) {
    switch (e.kind) {
    case Kind::Button: return f(static_cast<Button&>(e));
    case Kind::TextButton: return f(static_cast<TextButton&>(e));
    case Kind::Text: return f(static_cast<Text&>(e));
    case Kind::Input: return f(static_cast<Input&>(e));
    case Kind::Slider: return f(static_cast<Slider&>(e));
    case Kind::Picture: return f(static_cast<PictureElement&>(e));
    case Kind::Canvas: break;
    }
    return f(static_cast<Canvas&>(e));
}
template <class E> constexpr bool kHasHit = !std::is_same_v<decltype(&E::hit), decltype(&Element::hit)>;
template <class E> constexpr bool kHasTick = !std::is_same_v<decltype(&E::tick), decltype(&Element::tick)>;
} // namespace
void set_ports(Ports& p) { g_ports = &p; }
Ports& ports() { return *g_ports; }

void Element::draw(Surface& to, int32_t dx, int32_t dy) { as_its_kind(*this, [&](auto& e) { e.draw(to, dx, dy); }); }
uint32_t Element::message(Message m, int32_t value, uint32_t data) { return as_its_kind(*this, [&](auto& e) { return e.message(m, value, data); }); }
void Element::destroy() { as_its_kind(*this, [](auto& e) { e.destroy(); }); }
bool Element::hit(int32_t dx, int32_t dy) {
    return as_its_kind(*this, [&]<class E>(E& e) { if constexpr (kHasHit<E>) return e.hit(dx, dy); else return true; });
}
bool Element::hit_for_hint(int32_t dx, int32_t dy) { return kind == Kind::Slider || hit(dx, dy); }
void Element::tick(uint32_t ms) {
    as_its_kind(*this, [&]<class E>(E& e) {
        if constexpr (kHasTick<E>) e.tick(ms);
        else if (timer_function) ports().call(timer_function, {address_of(this), ms, timer_argument});
    });
}

void Element::create(int32_t new_id, int32_t new_x, int32_t new_y, Window& w, Kind k) {
    vtable = ports().element_vtable(int32_t(k));
    id = new_id;
    window = &w;
    hint = help = {};
    feels_mouse = visible = 1;
    grabs_mouse = locked = reports_hover = hovered = ticking = 0;
    area = {new_x, new_y, new_x + 100, new_y + 20};
    x = new_x;
    y = new_y;
    kind = k;
    timer_function = timer_argument = 0;
}
void Element::destroy_base() {
    vtable = ports().element_vtable(0);
    stop_timer();
    for (char* text : {hint.get(), help.get()}) if (text) host().release(text);
}
void delete_element(Element* e) {
    if (!e) return;
    e->destroy();
    host().release_later(e);            // the computer players change the small map while MenuSystem::tick() goes through its elements
}
void Element::set_size(int32_t width, int32_t height) {
    area.right = area.left + width;
    area.bottom = area.top + height;
}
static bool inside(const Rect& r, int32_t x, int32_t y) { return x >= r.left && x < r.right && y >= r.top && y < r.bottom; }
bool Element::contains(int32_t px, int32_t py) {
    return grabs_mouse || (visible && feels_mouse && inside(area, px, py) && hit(px - x, py - y));
}
bool Element::contains_for_hint(int32_t px, int32_t py) {
    return grabs_mouse || (visible && inside(area, px, py) && hit_for_hint(px - x, py - y));
}
void Element::move(int32_t to_x, int32_t to_y) {
    if (x == to_x && y == to_y) return;
    redraw();
    const int32_t dx = to_x - x, dy = to_y - y;
    area = {area.left + dx, area.top + dy, area.right + dx, area.bottom + dy};
    x = to_x;
    y = to_y;
    // The mouse is compared in the coordinates of the screen, although the area is in those of the window.
    if (hovered && !contains(menu().mouse_x, menu().mouse_y)) message(Message::MouseLeave);
    redraw();
}
void Element::lock() {
    if (locked) return;
    locked = 1;
    message(Message::Locked);
}
void Element::unlock() {
    if (!locked) return;
    locked = 0;
    message(Message::Unlocked);
}
void Element::show() {
    if (visible) return;
    visible = 1;
    window->pressed(id);
    redraw();
}
void Element::hide() {
    if (!visible) return;
    visible = 0;
    redraw();
}
char* copy_text(const char* text) {
    const size_t bytes = std::strlen(text) + 1;
    auto* const copy = static_cast<char*>(host().allocate(uint32_t(bytes)));
    std::memcpy(copy, text, bytes);
    return copy;
}
void Element::set_hint(const char* text) {
    if (hint) host().release(hint.get());
    hint = copy_text(text);
}
void Element::clear_hint() {
    if (hint) host().release(hint.get());
    hint = {};
}
void Element::set_help(int32_t reports, const char* text) {
    reports_hover = reports;
    if (help) host().release(help.get());
    help = text ? copy_text(text) : nullptr;
}
void Element::start_timer(uint32_t function, uint32_t argument) {
    if (!ticking) {
        menu().ticking.add(this);
        ticking = 1;
    }
    timer_argument = argument;
    timer_function = function;
}
void Element::stop_timer() {
    if (!ticking) return;
    menu().ticking.remove(address_of(this));
    timer_argument = timer_function = 0;
    ticking = 0;
}
void Element::redraw() { window->redraw(area, true); }
void Element::notify(Note note, uint32_t data) { window->notify(id, note, data); }
void Element::play_sound(uint32_t moment) { menu().play_sound(*window, id, kind, moment); }
MenuSystem& Element::menu() { return *window->menu; }

PictureSeries::PictureSeries(const char* file, Digits digits) : next(0) {
    std::strcpy(name, file);
    char* const end = std::strrchr(name, '_');
    if (!end) return;
    const auto digit = [](char c) { return c >= '0' && c <= '9'; };
    if (digits == Digits::Two && !(digit(end[1]) && digit(end[2]))) return;
    next = std::atoi(end + 1);
    *end = 0;
}
void PictureSeries::load(MenuSystem& menu, PictureRef& to, bool required) { load(menu, to, next++, required); }
void PictureSeries::load(MenuSystem& menu, PictureRef& to, int32_t number, bool required) const {
    char file[280];
    std::snprintf(file, sizeof file, "%s_%02d.spr", name, number);
    menu.load_picture(file, required, to);
}
} // namespace pc2::sim::gui
