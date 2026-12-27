// Putting elements into a window and finding them.
#include <algorithm>
#include <cstring>
#include "sim/animation.h"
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
// ---- new elements ------------------------------------------------------------------------------------------------
template <class E> static E* allocate() { return static_cast<E*>(host().allocate(sizeof(E))); }

bool Window::add_button(int32_t id, int32_t x, int32_t y, const char* picture, bool has_fourth_picture, bool is_down) {
    auto* const b = allocate<Button>();
    b->create(id, has_fourth_picture, x, y, *this, picture);
    add(b, id);
    b->message(Message::SetState, is_down, 0);
    return true;
}
bool Window::add_text_button(int32_t id, int32_t x, int32_t y, const char* font, const char* text, bool toggles, const char* picture) {
    auto* const b = allocate<TextButton>();
    b->create(id, x, y, font, text, picture, toggles, *this);
    add(b, id);
    return true;
}
bool Window::add_text(int32_t id, int32_t x, int32_t y, const char* font, const char* text) {
    auto* const t = allocate<Text>();
    const bool complete = t->create(id, x, y, font, text, *this);
    if (complete) add(t, id);
    else delete_element(t);
    return complete;
}
bool Window::add_input(int32_t id, int32_t x, int32_t y, const char* font, const char* text, int32_t width) {
    auto* const i = allocate<Input>();
    const bool complete = i->create(id, x, y, font, text, width, *this);
    if (complete) add(i, id);
    else delete_element(i);
    return complete;
}
bool Window::add_slider(int32_t id, int32_t x, int32_t y, int32_t length, const char* picture, int32_t style, bool vertical) {
    auto* const s = allocate<Slider>();
    s->create(id, style, x, y, length, picture, vertical, *this);
    add(s, id);
    return true;
}
bool Window::add_sprite(int32_t id, int32_t x, int32_t y, Sprite* sprite, bool owned) {
    PictureRef r{};
    r.sprite = sprite;
    auto* const p = allocate<PictureElement>();
    p->create_sprite(id, x, y, r, owned, *this);
    add(p, id);
    return true;
}
bool Window::add_picture(int32_t id, int32_t x, int32_t y, const char* picture) {
    PictureRef r{};
    if (!menu->load_picture(picture, false, r)) return false;
    auto* const p = allocate<PictureElement>();
    p->create_sprite(id, x, y, r, true, *this);
    add(p, id);
    return true;
}
bool Window::add_animation(int32_t id, int32_t x, int32_t y, AnimationSet& set) {
    auto* const p = allocate<PictureElement>();
    p->create_animation(id, x, y, set, "", false, *this);
    add(p, id);
    return true;
}
bool Window::add_animation(int32_t id, int32_t x, int32_t y, const char* animation) {
    AnimationSet* const set = load_animations(*context, *menu->archives, animation);
    if (!set) return false;
    auto* const p = allocate<PictureElement>();
    p->create_animation(id, x, y, *set, animation, true, *this);
    add(p, id);
    return true;
}
bool Window::add_film(int32_t id, int32_t x, int32_t y, const char* film, bool doubled) {
    auto* const p = allocate<PictureElement>();
    p->create_film(id, x, y, film, doubled, *this);
    add(p, id);
    return true;
}
Canvas* Window::add_canvas(int32_t id, int32_t x, int32_t y, int32_t width, int32_t height) {
    auto* const c = allocate<Canvas>();
    c->create(id, x, y, width, height, *this);
    add(c, id);
    return c;
}

// ---- the lists of elements ----------------------------------------------------------------------------------------
// Binary search. Where an id occurs twice the way of halving decides which one is found.
static int32_t search(const Window& w, int32_t id, bool to_insert) {
    if (w.count < 1) return to_insert ? 0 : -1;
    int32_t low = 0, high = w.count;
    if (w.count > 1) do {
        const int32_t middle = (high + low) >> 1, there = w.by_id[middle].id;
        if (there == id) return middle;
        (there < id ? low : high) = middle;
    } while (low < high - 1);
    if (w.by_id[low].id == id) return low;
    if (high < w.count && w.by_id[high].id == id) return high;
    return !to_insert ? -1 : w.by_id[low].id < id ? high : low;
}
int32_t Window::position_of(int32_t id) const { return search(*this, id, false); }
void Window::add(Element* e, int32_t id) { ports().add(*this, e, id); }
void Window::insert(Element* e, int32_t id) {
    {
        const Locked all(*menu->lock);
        if (count >= room) {
            constexpr int32_t kMoreRoom = 40;
            const auto grown = [&](Entry* old) {
                auto* const more = static_cast<Entry*>(host().allocate(uint32_t(room + kMoreRoom) * sizeof(Entry)));
                std::copy_n(old, room, more);
                std::memset(static_cast<void*>(more + room), 0, kMoreRoom * sizeof(Entry));
                if (old) host().release_later(old);     // the mouse looks for elements without the lock
                return more;
            };
            by_id = grown(by_id.get());
            in_order = grown(in_order.get());
            room += kMoreRoom;
        }
        const int32_t position = search(*this, id, true);
        std::copy_backward(&by_id[position], &by_id[count], &by_id[count + 1]);
        by_id[position] = in_order[count] = {e, id};
        ++count;
    }
    e->redraw();
}
int32_t Window::remove(int32_t id) {
    const Locked all(*menu->lock);
    for (int32_t i = 0; i < groups.count; ++i) pointer<Group>(groups.at(i))->ids.remove(uint32_t(id));
    const int32_t position = position_of(id);
    if (position == -1) return -1;
    Element* const e = by_id[position].element.get();
    menu->forget_element(e);
    int32_t place = 0;
    while (place < count && in_order[place].element.get() != e) ++place;
    if (place < count) std::copy(&in_order[place + 1], &in_order[count], &in_order[place]);
    e->redraw();
    delete_element(e);
    std::copy(&by_id[position + 1], &by_id[count], &by_id[position]);
    --count;
    changed_all = 1;
    return place <= count ? place : -1;
}
Element* Window::find(int32_t id) const {
    const int32_t position = position_of(id);
    return position == -1 ? nullptr : by_id[position].element.get();
}
Element* Window::find_or_report(int32_t id) const {
    Element* const e = find(id);
    if (!e) ports().report("Window::GadgetNotify: Gadget (%d) not found in window !", id);
    return e;
}
Element* Window::at(int32_t position, int32_t& id) const {
    if (position < 0 || position >= count) return nullptr;
    id = in_order[position].id;
    return in_order[position].element.get();
}
void Window::put_at(int32_t id, int32_t position) {
    const Entry entry = by_id[search(*this, id, true)];
    int32_t now = 0;
    while (now < count && in_order[now].element != entry.element) ++now;
    if (now == count || now == position) return;
    if (now < position) std::copy(&in_order[now + 1], &in_order[position + 1], &in_order[now]);
    else std::copy_backward(&in_order[position], &in_order[now], &in_order[now + 1]);
    in_order[position] = entry;
}
uint32_t Window::tell(int32_t id, Kind kind, Message m, int32_t value, uint32_t data) {
    const bool from_elsewhere = host().thread_id() != menu->thread;
    if (from_elsewhere) menu->lock->enter();
    Element* const e = find_or_report(id);
    const bool fits = e && (kind == Kind{} || kind == e->kind);
    const uint32_t answer = fits ? e->message(m, value, data) : 0;
    if (from_elsewhere) menu->lock->leave();
    if (e && !fits) {
        constexpr const char* kNames[] = {"button", "textbutton", "text", "input", "Slider", "Static"};
        ports().report("Window::GadgetNotify: Gadget is no '%s'!", kind <= Kind::Picture ? kNames[int(kind) - 1] : "unknown gadget");
    }
    return answer;
}
void Window::set_picture(int32_t id, const char* picture) {
    PictureRef r{};
    if (menu->load_picture(picture, false, r)) tell(id, Kind::Picture, Message::SetPicture, 1, ports().share(r));
}

// ---- single elements -------------------------------------------------------------------------------------------------
bool Window::move(int32_t id, int32_t x, int32_t y) { return ports().move(*this, id, x, y); }
bool Window::put(int32_t id, int32_t x, int32_t y) {
    const Locked all(*menu->lock);
    Element* const e = find(id);
    if (e) e->move(x, y);
    return e;
}
bool Window::centre(int32_t id, int32_t y) {
    Element* const e = find(id);
    if (e) e->move((e->area.left - e->area.right - inside.left + inside.right) / 2, y);
    return e;
}
void Window::set_range(int32_t id, int32_t first, int32_t last, bool reversed) {
    tell(id, Kind::Slider, Message::SetFirst, first);
    tell(id, Kind::Slider, Message::SetLast, last);
    tell(id, Kind::Slider, Message::SetReversed, (last > first) == reversed);
}
bool Window::position(int32_t id, int32_t& x, int32_t& y) { return ports().position(*this, id, x, y); }
bool Window::true_position(int32_t id, int32_t& x, int32_t& y) const {
    const Element* const e = find(id);
    if (!e) return false;
    x = e->x;
    y = e->y;
    return true;
}
bool Window::area_of(int32_t id, Rect& r) { return ports().area_of(*this, id, r); }
bool Window::true_area(int32_t id, Rect& r) const {
    const Element* const e = find(id);
    if (e) r = e->area;
    return e;
}
bool Window::size_of(int32_t id, int32_t& width, int32_t& height) const {
    const Element* const e = find(id);
    if (!e) return false;
    width = e->area.right - e->area.left;
    height = e->area.bottom - e->area.top;
    return true;
}
bool Window::lock(int32_t id, bool now) {
    Element* const e = find(id);
    if (e) now ? e->lock() : e->unlock();
    return e;
}
bool Window::show(int32_t id, bool now) {
    Element* const e = find(id);
    if (e) now ? e->show() : e->hide();
    return e;
}
bool Window::hide_now(int32_t id) {
    if (!show(id, false)) return false;
    changed_all = 1;
    return true;
}
int32_t Window::is_visible(int32_t id) const {
    const Element* const e = find(id);
    return e ? e->visible : 0;
}
void Window::set_feels_mouse(int32_t id, int32_t now) { if (Element* const e = find(id)) e->feels_mouse = now; }
void Window::set_hint(int32_t id, const char* text) { if (Element* const e = find(id)) e->set_hint(text); }
void Window::clear_hint(int32_t id) { if (Element* const e = find(id)) e->clear_hint(); }
void Window::set_help(int32_t id, int32_t reports_hover, const char* text) { if (Element* const e = find(id)) e->set_help(reports_hover, text); }

// ---- groups --------------------------------------------------------------------------------------------------------------
int32_t Window::add_group(Group::Kind kind, std::span<const int32_t> ids) {
    auto* const g = static_cast<Group*>(host().allocate(sizeof(Group)));
    g->ids.create();
    if (ids.empty()) return -1;                             // the original forgets the group
    for (const int32_t id : ids) {
        if (id == -1) break;
        g->ids.add(uint32_t(id));
    }
    g->kind = kind;
    const int32_t group_number = groups.add(g);
    set_up_group(*g);
    return group_number;
}
static void delete_group(Group* g) {
    if (!g) return;
    g->ids.destroy();
    host().release(g);
}
bool Window::remove_group(int32_t group_number) {
    auto* const g = pointer<Group>(groups.at(group_number));
    if (!g) return false;
    const bool removed = groups.remove_at(group_number);
    delete_group(g);
    return removed;
}
void Window::remove_groups() {
    for (int32_t i = 0; i < groups.count; ++i) delete_group(pointer<Group>(groups.at(i)));
    groups.clear();
}
void Window::set_up_group(Group& g) {
    const auto id_at = [&](int32_t i) { return int32_t(g.ids.at(i)); };
    const auto first = [&](auto is_chosen) {
        for (int32_t i = 0; i < g.ids.count; ++i) if (is_chosen(*find_or_report(id_at(i)))) return i;
        return -1;
    };
    if (g.kind == Group::Kind::OneDown) {
        int32_t down = first([](Element& e) { return e.message(Message::IsPressed) == 1; });
        if (down == -1) find_or_report(id_at(down = 0))->message(Message::SetState, 1);
        set_in_group(g, id_at(down));
    } else if (g.kind == Group::Kind::OneVisible) {
        if (const int32_t visible = first([](Element& e) { return e.visible != 0; }); visible != -1) set_in_group(g, id_at(visible));
        else find_or_report(id_at(0))->show();
    }
}
// The element id was pressed, or shown: the others give way.
void Window::set_in_group(Group& g, int32_t id) {
    const bool one_down = g.kind == Group::Kind::OneDown;
    if (one_down || g.kind == Group::Kind::OneDownOrNone) {
        Element& pressed_one = *find_or_report(id);
        if (!pressed_one.message(Message::IsPressed)) {
            pressed_one.unlock();
            return;
        }
        for (int32_t i = 0, n = g.ids.count; i < n; ++i) {
            const auto other = int32_t(g.ids.at(i));
            Element& e = *find_or_report(other);
            if (other == id) {
                if (one_down) e.lock();
                continue;
            }
            e.message(Message::SetState, 0);
            if (one_down) e.unlock();
        }
    } else if (g.kind == Group::Kind::OneVisible) {
        for (int32_t i = 0, n = g.ids.count; i < n; ++i)
            if (const auto other = int32_t(g.ids.at(i)); other != id) find_or_report(other)->hide();
    } else return;
    menu->draws_at_once = 1;
}
void Window::pressed(int32_t id) {
    for (int32_t i = 0, n = groups.count; i < n; ++i) {
        Group& g = *pointer<Group>(groups.at(i));
        const int32_t position = g.ids.position_of(uint32_t(id));
        if (position == -1) continue;
        if (g.kind == Group::Kind::InOrder) {
            const auto next = int32_t(g.ids.at(position + 1 >= g.ids.count ? 0 : position + 1));
            menu->take_keyboard(*find(next));
            menu->give_keyboard(*this, next);
        } else set_in_group(g, id);
        return;
    }
}

// ---- keys --------------------------------------------------------------------------------------------------------------------
void Window::add_hotkey(int32_t id, int32_t key) {
    for (int32_t i = 0; i < hotkeys.count; ++i)
        if (const auto* const h = pointer<Hotkey>(hotkeys.at(i)); h && h->id == id && h->key == key) return;
    auto* const h = static_cast<Hotkey*>(host().allocate(sizeof(Hotkey)));
    *h = {id, key};
    hotkeys.add(h);
}
bool Window::press_hotkey(int32_t key) {
    bool found = false;
    for (int32_t i = 0, n = hotkeys.count; i < n; ++i) {
        const auto* const h = pointer<Hotkey>(hotkeys.at(i));
        if (!h || h->key != key) continue;
        if (Element* const e = find(h->id)) {
            e->message(Message::Click, key);
            found = true;
        }
    }
    return found;
}

// ---- the mouse ---------------------------------------------------------------------------------------------------------------
bool Window::contains(const Point& p) const { return p.x >= area.left && p.x < area.right && p.y >= area.top && p.y < area.bottom; }
static bool nothing_above(const Window& w, const Point& p, const Element* e) {
    for (int32_t i = w.count - 1; i >= 0; --i) {
        Element* const other = w.in_order[i].element.get();
        if (other == e) return true;
        if (other && other->contains(p.x, p.y)) return false;
    }
    return true;
}
bool Window::is_on(const Point& mouse, Element* e) const {
    Point p = mouse;
    to_inside(p);
    return e && nothing_above(*this, p, e) && e->contains(p.x, p.y);
}
bool Window::is_on_for_hint(const Point& mouse, Element* e) const {
    Point p = mouse;
    to_inside(p);
    return e && nothing_above(*this, p, e) && e->contains_for_hint(p.x, p.y);
}
Element* Window::element_at(const Point& mouse, bool& on_window) const {
    Point p = mouse;
    to_inside(p);
    on_window = true;
    for (int32_t i = count - 1; i >= 0; --i)
        if (Element* const e = in_order[i].element.get(); e && e->contains(p.x, p.y)) return e;
    if (Sprite* const s = composed ? composed.get() : background.sprite.get()) on_window = s->is_visible_at(p.x, p.y);
    return nullptr;
}
Element* Window::nearest_slider(const Point& mouse, int32_t& distance) const {
    Point p = mouse;
    to_inside(p);
    Element* nearest = nullptr;
    distance = 0;
    for (int32_t i = count - 1; i >= 0; --i) {
        Element& e = *in_order[i].element;
        if (e.kind != Kind::Slider || !e.visible || e.message(Message::GetSliderStyle) || !e.message(Message::GetStep)) continue;
        const int32_t dx = p.x - (e.area.right - e.area.left) / 2 - e.area.left, dy = p.y - (e.area.bottom - e.area.top) / 2 - e.area.top;
        const int32_t squared = dx * dx + dy * dy;
        if (nearest && squared >= distance) continue;
        nearest = &e;
        distance = squared;
    }
    return nearest;
}
} // namespace pc2::sim::gui
