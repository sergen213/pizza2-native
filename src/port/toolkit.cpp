// Windows, their elements and the menu system: puts src/sim/gui_* in the place of the original's functions.
#include "port/system.h"
#include "port/toolkit.h"
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <string>
#include "core/log.h"
#include "game/internal.h"
#include "port/guest_io.h"
#include "port/port.h"
#include "port/screen.h"
#include "port/seam.h"
#include "port/startup.h"
#include "sim/game.h"
#include "sim/gui_button.h"
#include "sim/gui_canvas.h"
#include "sim/gui_cursor.h"
#include "sim/gui_input.h"
#include "sim/gui_menu.h"
#include "sim/gui_picture.h"
#include "sim/gui_slider.h"
#include "sim/gui_text.h"
#include "sim/gui_text_button.h"
#include "sim/gui_tooltip.h"
#include "sim/gui_window.h"
#include "sim/host.h"
#include "sim/page_subjects.h"
#include "sim/window_ports.h"

namespace pc2::port {
using namespace guest;
using namespace sim::gui;
using sim::AnimationSet;
using sim::Point;
using sim::Rect;
using sim::Size;
using sim::Sprite;
using sim::Surface;
namespace {
uint32_t u(int32_t v) { return uint32_t(v); }
addr at(const void* p) { return to_guest(p); }

// Functions that others hook: src/mirror/recorder.cpp, src/game/widescreen.cpp and input.cpp.
Seam g_add(0x530f80), g_move(0x531400), g_position(0x5314a0), g_area(0x5314f0), g_line(0x521790), g_fill(0x5219a0), g_bake(0x52a440), g_bullet(0x52d1c0),
    g_erase_cursor(0x51eb50), g_draw_cursor(0x51ebf0), g_process(0x525fd0), g_draw_if_changed(0x526100);

struct Adapter final : Ports {
    static constexpr addr kListsLock = 0x584180, kEnd = 0x57c0d8, kHasFocus = 0x584504, kMouse = 0x5841f8, kGameClick = 0x584220, kWindowClick = 0x584228;
    static constexpr uint32_t kShared = 0x100, kPoint = 0xc0;       // places in the scratch memory
    static constexpr addr kTimeGetTime = 0x55c294, kQueryPerformanceCounter = 0x55c054, kQueryPerformanceFrequency = 0x55c078, kSleep = 0x55c08c,
        kWaitForSingleObject = 0x55c090, kSetEvent = 0x55c094,
                          kSetCursorPos = 0x55c1fc, kClientToScreen = 0x55c228, kScreenToClient = 0x55c24c;

    uint32_t list_vtable() override { return 0x55c774; }
    uint32_t element_vtable(int32_t kind) override {
        constexpr addr kTables[] = {0x55c720, 0x55c704, 0x55c7e8, 0x55c7cc, 0x55c758, 0x55c78c, 0x55c7b0, 0x55c73c}; // by Kind
        return kTables[kind];
    }
    uint32_t window_vtable() override { return 0x55c808; }
    uint32_t menu_vtable() override { return 0x55c778; }
    uint32_t tooltip_vtable() override { return 0x55c804; }
    sim::Lock& lists_lock() override { return ref<sim::Lock>(kListsLock); }

    uint32_t milliseconds() override { return system_call(kTimeGetTime); }
    int64_t counter() override {
        int64_t& count = scratch<int64_t>();
        system_call(kQueryPerformanceCounter, {at(&count)});
        return count;
    }
    int64_t counts_per_second() override {
        int64_t& count = scratch<int64_t>();
        system_call(kQueryPerformanceFrequency, {at(&count)});
        return count;
    }
    void nap() override { system_call(kSleep, {1}); }
    void wait_for_input(uint32_t ms) override { game::wait_for_input(ms); }
    bool is_ending() override { return system_call(kWaitForSingleObject, {ref<uint32_t>(kEnd), 0}) == 0; }
    void end_program() override { system_call(kSetEvent, {ref<uint32_t>(kEnd)}); }

    void add(Window& w, Element* e, int32_t id) override { g_add.hooked() ? void(g_add.call(at(&w), {at(e), u(id)})) : w.insert(e, id); }
    bool move(Window& w, int32_t id, int32_t x, int32_t y) override {
        return g_move.hooked() ? g_move.call(at(&w), {u(id), u(x), u(y)}) != 0 : w.put(id, x, y);
    }
    bool position(Window& w, int32_t id, int32_t& x, int32_t& y) override {
        if (!g_position.hooked()) return w.true_position(id, x, y);
        Point& p = scratch<Point>(kPoint) = {x, y};
        const bool found = g_position.call(at(&w), {u(id), at(&p.x), at(&p.y)}) != 0;
        x = p.x;
        y = p.y;
        return found;
    }
    bool area_of(Window& w, int32_t id, Rect& area) override {
        if (!g_area.hooked()) return w.true_area(id, area);
        Rect& r = scratch<Rect>(kPoint) = area;
        const bool found = g_area.call(at(&w), {u(id), at(&r)}) != 0;
        area = r;
        return found;
    }
    void draw_line(Canvas& c, Point from, Point to, const Brush* b) override {
        if (!g_line.hooked()) return c.line_pixels(from.x, from.y, to.x, to.y, b);
        const addr brush = !b ? 0 : share(b, sizeof *b);
        g_line.call(at(&c), {u(from.x), u(from.y), u(to.x), u(to.y), brush});
    }
    void fill(Canvas& c, const Rect& r, Colour colour) override {
        if (!g_fill.hooked()) return c.fill_pixels(r.left, r.top, r.right, r.bottom, colour);
        g_fill.call(at(&c), {u(r.left), u(r.top), u(r.right), u(r.bottom), colour});
    }
    void bake(Slider& s) override { g_bake.hooked() ? void(g_bake.call(at(&s), {})) : s.bake(); }
    void draw_bullet(Surface& s, int32_t x, int32_t y, int32_t radius, Colour colour) override {
        if (!g_bullet.hooked()) return sim::gui::draw_bullet(s, x, y, radius, colour);
        g_bullet.call(0, {at(&s), u(x), u(y), u(radius), colour});
    }
    // By number: src/port/films.cpp has the function, and src/mirror a hook on it.
    void show_frame(PictureElement& p) override { thiscall(0x52bbc0, at(&p), {at(&sim::drawing_ports().display_surface()), p.film->film.value}); }
    bool erase_cursor(Cursor& c, Surface& from, Rect& place) override {
        if (!g_erase_cursor.hooked()) return c.erase(from, place);
        Rect& r = scratch<Rect>(kPoint) = place;
        const bool erased = g_erase_cursor.call(at(&c), {at(&from), at(&r)}) != 0;
        place = r;
        return erased;
    }
    bool draw_cursor(Cursor& c, Surface& to, Point mouse, Rect& changed) override {
        if (!g_draw_cursor.hooked()) return c.draw(to, &mouse, &changed);
        Rect& r = scratch<Rect>(kPoint);
        const bool drawn = g_draw_cursor.call(at(&c), {at(&to), u(mouse.x), u(mouse.y), at(&r)}) != 0;
        changed = r;
        return drawn;
    }
    void draw_cursor(Cursor& c, Surface& to) override {
        if (!g_draw_cursor.hooked()) c.draw(to, nullptr, nullptr);
        else g_draw_cursor.call(at(&c), {at(&to), u(Cursor::kKeep), u(Cursor::kKeep), 0});
    }
    void process(MenuSystem& s, const InputMessage& m) override {
        g_process.hooked() ? void(g_process.call(at(&s), {u(m.message), m.first, m.second})) : s.process(m);
    }
    void draw_if_changed(MenuSystem& s) override { g_draw_if_changed.hooked() ? void(g_draw_if_changed.call(at(&s), {})) : s.draw_if_changed(); }
    void draw_background(Sprite& s, Surface& to, int32_t x, int32_t y) override { game::draw_window_skin(at(&s), at(&to), x, y); }
    void draw_background(sim::Picture& p, Surface& to, int32_t x, int32_t y) override { game::draw_window_picture(at(&p), at(&to), x, y); }
    void draw_element(Sprite& s, Surface& to, int32_t x, int32_t y) override { game::draw_element_picture(at(&s), at(&to), x, y); }

    void receive_messages(MenuSystem* m) override { set_message_receiver(m); }
    void put_mouse(MenuSystem& s, Point p) override {
        Point& screen = scratch<Point>(kPoint) = p;
        system_call(kClientToScreen, {s.system_window, at(&screen)});
        system_call(kSetCursorPos, {u(screen.x), u(screen.y)});
    }
    Point to_window(MenuSystem& s, Point p) override {
        Point& window = scratch<Point>(kPoint) = p;
        system_call(kScreenToClient, {s.system_window, at(&window)});
        return window;
    }
    int32_t& has_focus() override { return ref<int32_t>(kHasFocus); }

    Mouse& mouse() override { return ref<Mouse>(kMouse); }
    Point& window_click() override { return ref<Point>(kWindowClick); }
    Point& game_click() override { return ref<Point>(kGameClick); }
    using Ports::share;
    uint32_t share(const void* p, uint32_t bytes) override {
        if (reinterpret_cast<uintptr_t>(p) < kArenaEnd) return at(p);
        constexpr uint32_t kLong = 0x4000, kMostLong = 0x4000;          // whole texts lie behind everything else
        const bool is_long = bytes > kScratchBytes - kShared;
        return at(std::memcpy(&scratch<uint8_t>(is_long ? kLong : kShared), p, is_long ? std::min(bytes, kMostLong) : bytes));
    }
    uint32_t call(uint32_t function, std::initializer_list<uint32_t> arguments) override { return guest::call(function, arguments); }
    bool is_too_late(Window& w, int32_t id, Note note) override {
        if (!sim::has_game()) return false;
        sim::Window kind;
        return sim::window_ports().kind_of(w, kind) && sim::is_too_late(kind, id, note);
    }
    uint32_t box_handler() override { return 0x526830; }
    void report(const char* problem, ...) override {
        char text[1024];
        va_list arguments;
        va_start(arguments, problem);
        std::vsnprintf(text, sizeof text, problem, arguments);
        va_end(arguments);
        log::warn(log::Cat::App, "windows: {}", text);
    }
} g_ports;

// ---- functions whose arguments the original passes in another way -----------------------------------------------------------
// printf and its like
constexpr Replacement free_arguments(addr function, const char* name, std::array<uint8_t, 5> expected, Handler h) {
    return {function, name, expected, h, 0, true};
}

template <class T> uint32_t delete_object(T& t, uint32_t flags) {
    t.destroy();
    if (flags & 1) sim::host().release(&t);
    return at(&t);
}
uint32_t delete_base(Element& e, uint32_t flags) {
    e.destroy_base();
    if (flags & 1) sim::host().release(&e);
    return at(&e);
}
uint32_t delete_window_object(Window& w, uint32_t flags) {
    if (flags & 1) delete_window(&w);
    else w.destroy();
    return at(&w);
}
uint32_t always_hit(Element&, int32_t, int32_t) { return 1; }
void tick_element(Element& e, uint32_t ms) { e.tick(ms); }
uint32_t hit_for_hint(Element& e, int32_t x, int32_t y) { return e.hit_for_hint(x, y); }

// Window
template <Kind K, Message M> uint32_t tell(Window& w, int32_t id) { return w.tell(id, K, M); }
template <Kind K, Message M> uint32_t tell_value(Window& w, int32_t id, int32_t value) { return w.tell(id, K, M, value); }
template <Kind K, Message M> uint32_t tell_data(Window& w, int32_t id, uint32_t data) { return w.tell(id, K, M, 0, data); }
template <Kind K, Message M> uint32_t tell_both(Window& w, int32_t id, int32_t value, uint32_t data) { return w.tell(id, K, M, value, data); }
template <Kind K> uint32_t set_state(Window& w, int32_t id, int32_t down) { return w.tell(id, K, Message::SetState, down != 0); }
uint32_t set_repeating(Window& w, int32_t id) { return w.tell(id, Kind::Button, Message::SetMode, int32_t(PressMode::Repeat)); }
uint32_t set_format(Window& w, int32_t id, Kind k, Format f) { return w.tell(id, k, Message::SetFormat, 0, g_ports.share(f)); }
uint32_t set_text_format(Window& w, int32_t id, int32_t align, int32_t width, int32_t height, int32_t vertical) {
    return set_format(w, id, Kind::Text, {int16_t(width), int16_t(height), 0, 0, align, vertical});
}
uint32_t set_button_format(Window& w, int32_t id, int32_t align, int32_t width, int32_t height, int32_t reserved, int32_t text_offset) {
    return set_format(w, id, Kind::TextButton, {int16_t(width), int16_t(height), int16_t(reserved), int16_t(text_offset), align, 0});
}
void set_button_colours(Window& w, int32_t id, Colour normal, Colour hover, Colour active) {
    w.tell(id, Kind::TextButton, Message::SetColour, int32_t(normal));
    w.tell(id, Kind::TextButton, Message::SetHoverColour, int32_t(hover));
    w.tell(id, Kind::TextButton, Message::SetActiveColour, int32_t(active));
}
void set_range(Window& w, int32_t id, int32_t first, int32_t last, int32_t reversed) { w.set_range(id, first, last, reversed != 0); }
uint32_t sprite_of(Window& w, int32_t id) {
    const PictureRef* const p = w.picture(id);
    return p ? p->sprite.value : 0;
}
int32_t kind_of(Window& w, int32_t id) {
    const Element* const e = w.find(id);
    return e ? int32_t(e->kind) : -1;
}
uint32_t add_sprite(Window& w, int32_t id, int32_t x, int32_t y, Sprite* s, int32_t owned) { return w.add_sprite(id, x, y, s, owned != 0); }
uint32_t add_button(Window& w, int32_t id, int32_t x, int32_t y, const char* file, int32_t has_fourth, int32_t down) {
    return w.add_button(id, x, y, file, has_fourth != 0, down != 0);
}
uint32_t add_text_button(Window& w, int32_t id, int32_t x, int32_t y, const char* font, const char* text, int32_t toggles, const char* file) {
    return w.add_text_button(id, x, y, font, text, toggles != 0, file);
}
uint32_t add_slider(Window& w, int32_t id, int32_t x, int32_t y, int32_t length, const char* file, int32_t style, int32_t vertical) {
    return w.add_slider(id, x, y, length, file, style, vertical != 0);
}
uint32_t add_animation_set(Window& w, int32_t id, int32_t x, int32_t y, AnimationSet* s) { return w.add_animation(id, x, y, *s); }
uint32_t add_animation(Window& w, int32_t id, int32_t x, int32_t y, const char* file) { return w.add_animation(id, x, y, file); }
uint32_t add_film(Window& w, int32_t id, int32_t x, int32_t y, const char* file, int32_t doubled) { return w.add_film(id, x, y, file, doubled != 0); }
uint32_t add_canvas(Window& w, int32_t id, int32_t x, int32_t y, int32_t width, int32_t height, int32_t /*bits per pixel*/) {
    return at(w.add_canvas(id, x, y, width, height));
}
uint32_t find(Window& w, int32_t id) { return at(w.find(id)); }
uint32_t find_or_report(Window& w, int32_t id) { return at(w.find_or_report(id)); }
uint32_t element_at_position(Window& w, int32_t position, int32_t* id) { return at(w.at(position, *id)); }
uint32_t position(Window& w, int32_t id, int32_t* x, int32_t* y) { return w.true_position(id, *x, *y); }
uint32_t area_of(Window& w, int32_t id, Rect& r) { return w.true_area(id, r); }
int32_t is_visible(Window& w, int32_t id) { return w.is_visible(id); }
uint32_t size_of(Window& w, int32_t id, int32_t* width, int32_t* height) { return w.size_of(id, *width, *height); }
uint32_t lock_or_unlock(Window& w, int32_t id, int32_t locked) { return w.lock(id, locked != 0); }
uint32_t lock(Window& w, int32_t id) { return w.lock(id, true); }
uint32_t show_or_hide(Window& w, int32_t id, int32_t shown) { return w.show(id, shown != 0); }
uint32_t show(Window& w, int32_t id) { return w.show(id, true); }
void to_outside(Window& w, int32_t* x, int32_t* y) { Point p{*x, *y}; w.to_outside(p); *x = p.x; *y = p.y; }
void to_inside(Window& w, int32_t* x, int32_t* y) { Point p{*x, *y}; w.to_inside(p); *x = p.x; *y = p.y; }
void redraw(Window& w, const Rect& part, int32_t from_inside) { w.redraw(part, from_inside != 0); }
void set_end_function(Window& w, uint32_t function, uint32_t argument) { w.end_function = function; w.end_argument = argument; }
int32_t add_group(Window& w, Group::Kind kind, int32_t count, const int32_t* ids) { return w.add_group(kind, {ids, size_t(count < 0 ? 0 : count)}); }
int32_t count_elements(Window& w) { return w.count; }
int32_t number_of(Window* w) { return w ? w->number : -1; }
// (window, id, format, ...)
void print_text(Call& c) {
    ref<Window>(c.args[0]).tell(int32_t(c.args[1]), Kind{}, Message::SetText, 0, g_ports.share_text(format(ptr<char>(c.args[2]), c.args + 3).c_str()));
}
// (window, kind, count, ids...)
void add_group_of(Call& c) {
    c.r.eax = u(add_group(ref<Window>(c.args[0]), Group::Kind(c.args[1]), int32_t(c.args[2]), reinterpret_cast<const int32_t*>(c.args + 3)));
}

// Canvas
void canvas_line(Canvas& c, int32_t x0, int32_t y0, int32_t x1, int32_t y1, Colour colour) { c.line(x0, y0, x1, y1, colour); }
void canvas_brush(Canvas& c, int32_t x0, int32_t y0, int32_t x1, int32_t y1, const Brush* b) { c.line_pixels(x0, y0, x1, y1, b); }
void canvas_size(Canvas& c, int32_t* width, int32_t* height) { const Size s = c.size(); *width = s.width; *height = s.height; }
uint32_t canvas_context(Canvas& c) { return at(c.context.get()); }
void canvas_function(Canvas& c, uint32_t /*unused*/, uint32_t function, uint32_t argument) { c.set_draw_function(function, argument); }

// Menu system
uint32_t open_plain(MenuSystem& m, Rect place, uint32_t handler) { return m.open(place, handler); }
uint32_t open_with_sprite(MenuSystem& m, int32_t x, int32_t y, const char* file, uint32_t handler) { return m.open(x, y, file, handler); }
uint32_t open_with_image(MenuSystem& m, const char* file, uint32_t handler) { return m.open(file, handler); }
uint32_t find_window(MenuSystem& m, int32_t number, int32_t* position) { return at(m.find(number, position)); }
uint32_t box_style(MenuSystem& m) { return at(&m.box); }
void set_modal(MenuSystem& m, Window* w) { m.modal = w; }
void end_modal(MenuSystem& m) { m.modal = {}; }
void set_clearing(MenuSystem& m, int32_t clears) { m.draws_all = 1; m.clears_screen = clears; }
void changed_values(MenuSystem& m, Rect r) { m.changed_part(r); }
uint32_t load_font(MenuSystem& m, const char* file) { return at(m.load_font(file)); }
void set_hint_font(MenuSystem& m, const char* file) { m.tooltip->set_font(file); }
uint32_t hint_font(Tooltip& t) { return at(t.font.get()); }
void set_hint_place(MenuSystem& m, int32_t x, int32_t y) { m.hint_x = x; m.hint_y = y; }
uint32_t load_picture(MenuSystem& m, const char* file, int32_t required, PictureRef& to) { return m.load_picture(file, required != 0, to); }
void release_picture(MenuSystem& m, const PictureRef& p) { m.release_picture(p.name); }
void set_handler(MenuSystem& m, uint32_t handler) { m.handler = handler; }
void set_sound(MenuSystem& m, uint32_t function) { m.sound_function = function; }
uint32_t load_cursor(MenuSystem& m, const char* file) { return at(m.load_cursor(file)); }
void show_cursor(MenuSystem& m, int32_t shown, int32_t dx, int32_t dy) { m.show_cursor(shown != 0, dx, dy); }
void turn_cursor(MenuSystem& m, uint32_t eighths, int32_t checkered) { m.cursor->turn(eighths, checkered != 0); }
uint32_t cursor_turned(MenuSystem& m) { return m.cursor->turned(); }
uint32_t cursor_is_checkered(MenuSystem& m) { return m.cursor ? u(m.cursor->is_checkered) : 0; }
void cursor_position(MenuSystem& m, int32_t* x, int32_t* y) { *x = m.cursor ? m.cursor->x : 0; *y = m.cursor ? m.cursor->y : 0; }
void set_mouse(MenuSystem& m, int32_t x, int32_t y, int32_t drops_moves, int32_t tells) { m.set_mouse(x, y, drops_moves != 0, tells != 0); }
void drop_input(MenuSystem& m, int32_t keys, int32_t mouse) { m.drop_input(keys != 0, mouse != 0); }
void give_keyboard(MenuSystem& m, Window* w, int32_t id) { if (w) m.give_keyboard(*w, id); }
void add_input(MenuSystem& m, int32_t, int32_t message, uint32_t first, uint32_t second) { m.add_input({message, first, second}); }
void process(MenuSystem& m, int32_t message, uint32_t first, uint32_t second) { m.process({message, first, second}); }
uint32_t run_once(MenuSystem& m, int32_t measures) { return u(m.run_once(measures != 0)); }
uint32_t tell_game(MenuSystem& m, Note note, uint32_t value) { return m.tell_game(note, value); }
uint32_t load_box_border(MenuSystem& m, const char* name) { return m.load_box_border(name); }
void answer_box(Call& c) { MenuSystem::answer_box(ref<Window>(c.args[0]), int32_t(c.args[1]), Note(c.args[2])); }       // (window, id, note, value)
void tell_player(Call& c) {                                             // (menu system, format, ...); returns whether it was shown
    auto& m = ref<MenuSystem>(c.args[0]);
    const std::string text = format(ptr<char>(c.args[1]), c.args + 2);
    const char* const ok[] = {m.box.ok.get()};
    c.r.eax = m.ask(text.c_str(), ok) != -1;
}
void ask(Call& c) {                                                     // (menu system, text, number of buttons, texts...)
    std::array<const char*, 32> buttons;
    const auto count = std::min(size_t(c.args[2]), buttons.size());
    for (size_t i = 0; i < count; ++i) buttons[i] = ptr<char>(c.args[3 + i]);
    c.r.eax = u(ref<MenuSystem>(c.args[0]).ask(ptr<char>(c.args[1]), {buttons.data(), count}));
}

// Mouse cursor and hints
uint32_t erase_cursor(Cursor& c, Surface& from, Rect& place) { return c.erase(from, place); }
uint32_t draw_cursor(Cursor& c, Surface& to, int32_t x, int32_t y, Rect* changed) {
    const Point mouse{x, y};
    return c.draw(to, x == Cursor::kKeep ? nullptr : &mouse, changed);
}
uint32_t create_cursor(Cursor& c, MenuSystem& m) { c.create(m); return at(&c); }

constexpr Replacement kFunctions[] = {
    // Elements: the functions in the tables of their classes
    method<delete_base>                  (0x520af0, "delete element",             {0x56, 0x8b, 0xf1, 0xe8, 0x18}),
    method<tick_element>                 (0x520fb0, "tick of an element",         {0x8b, 0x41, 0x44, 0x85, 0xc0}),
    method<always_hit>                   (0x520ff0, "hit of an element",          {0xb8, 0x01, 0x00, 0x00, 0x00}),
    method<hit_for_hint>                 (0x51fa60, "hit for a hint",             {0x8b, 0x54, 0x24, 0x08, 0x8b}),
    method<delete_object<Button>>        (0x51f210, "delete button",              {0x56, 0x8b, 0xf1, 0xe8, 0x18}),
    native<&Button::draw>                (0x51f2b0, "draw button",                {0x8b, 0x81, 0x64, 0x01, 0x00}),
    native<&Button::message>             (0x51f310, "message to button",          {0x8b, 0x44, 0x24, 0x04, 0x53}),
    native<&Button::hit>                 (0x51f980, "hit of a button",            {0x8b, 0x81, 0x64, 0x01, 0x00}),
    method<delete_object<TextButton>>    (0x52d690, "delete text button",         {0x56, 0x8b, 0xf1, 0xe8, 0x18}),
    native<&TextButton::draw>            (0x52d750, "draw text button",           {0x83, 0xec, 0x30, 0x53, 0x55}),
    native<&TextButton::message>         (0x52dac0, "message to text button",     {0x8b, 0x44, 0x24, 0x04, 0x53}),
    method<delete_object<Text>>          (0x52bd50, "delete text",                {0x56, 0x8b, 0xf1, 0xe8, 0x18}),
    native<&Text::draw>                  (0x52be20, "draw text",                  {0x83, 0xec, 0x10, 0x53, 0x55}),
    native<&Text::message>               (0x52bfe0, "message to text",            {0x8b, 0x44, 0x24, 0x04, 0x55}),
    native<draw_bullet>                  (0x52d1c0, "draw bullet",                {0x83, 0xec, 0x24, 0x8b, 0x44}),
    method<delete_object<Input>>         (0x5221c0, "delete input",               {0x56, 0x8b, 0xf1, 0xe8, 0x18}),
    native<&Input::draw>                 (0x522250, "draw input",                 {0x83, 0xec, 0x14, 0x53, 0x55}),
    native<&Input::message>              (0x522360, "message to input",           {0x8b, 0x44, 0x24, 0x04, 0x55}),
    method<delete_object<Slider>>        (0x529140, "delete slider",              {0x56, 0x8b, 0xf1, 0xe8, 0x38}),
    native<&Slider::draw>                (0x529370, "draw slider",                {0x83, 0xec, 0x2c, 0x53, 0x55}),
    native<&Slider::message>             (0x5299c0, "message to slider",          {0x8b, 0x44, 0x24, 0x04, 0x83}),
    native<&Slider::hit>                 (0x52ab00, "hit of a slider",            {0x83, 0xec, 0x14, 0x53, 0x55}),
    method<hit_for_hint>                 (0x52ac40, "hit of a slider for a hint", {0xb8, 0x01, 0x00, 0x00, 0x00}),
    native<&Slider::bake>                (0x52a440, "bake slider",                {0x55, 0x8b, 0xec, 0x83, 0xe4}),
    method<delete_object<PictureElement>>(0x52b210, "delete picture",             {0x56, 0x8b, 0xf1, 0xe8, 0x18}),
    native<&PictureElement::draw>        (0x52b390, "draw picture",               {0x56, 0x8b, 0xf1, 0x8b, 0x86}),
    native<&PictureElement::message>     (0x52b4c0, "message to picture",         {0x8b, 0x44, 0x24, 0x04, 0x83}),
    native<&PictureElement::hit>         (0x52b9e0, "hit of a picture",           {0x8b, 0x81, 0xa4, 0x00, 0x00}),
    native<&PictureElement::tick>        (0x52bad0, "tick of a picture",          {0x56, 0x8b, 0xf1, 0x57, 0x83}),
    method<delete_object<Canvas>>        (0x521160, "delete canvas",              {0x56, 0x8b, 0xf1, 0xe8, 0x38}),
    native<&Canvas::draw>                (0x521270, "draw canvas",                {0x53, 0x56, 0x8b, 0xf1, 0x57}),
    native<&Canvas::message>             (0x521390, "message to canvas",          {0x51, 0x8b, 0x44, 0x24, 0x08}),
    native<&Canvas::hit>                 (0x521630, "hit of a canvas",            {0x83, 0xec, 0x0c, 0x53, 0x8b}),
    native<&Canvas::tick>                (0x521e50, "tick of a canvas",           {0x51, 0x53, 0x55, 0x8b, 0xe9}),
    // Elements: functions that windows and the game call
    native<&Element::move>       (0x520c20, "move element",                 {0x55, 0x8b, 0x6c, 0x24, 0x08}),
    native<&Element::start_timer>(0x520f30, "start timer of an element",    {0x56, 0x8b, 0xf1, 0x8b, 0x46}),
    native<&Canvas::clear>       (0x521380, "clear canvas",                 {0x8b, 0x49, 0x60, 0x6a, 0xff}),
    method<canvas_line>          (0x521740, "line on canvas",               {0x83, 0xec, 0x0c, 0x8b, 0x44}),
    method<canvas_brush>         (0x521790, "line on canvas with a brush",  {0x83, 0xec, 0x08, 0x53, 0x55}),
    native<&Canvas::fill_pixels> (0x5219a0, "fill canvas",                  {0x83, 0xec, 0x08, 0x53, 0x55}),
    native<&Canvas::frame>       (0x521a50, "frame on canvas",              {0x83, 0xec, 0x0c, 0x8b, 0x44}),
    method<canvas_size>          (0x521ae0, "size of canvas",               {0x8b, 0x44, 0x24, 0x08, 0x8b}),
    method<canvas_context>       (0x521b10, "context of canvas",            {0x8b, 0x51, 0x6c, 0x85, 0xd2}),
    native<&Element::redraw>     (0x521b30, "redraw element",               {0x8d, 0x41, 0x28, 0x8b, 0x49}),
    method<canvas_function>      (0x521b40, "set draw function of canvas",  {0x56, 0x8b, 0xf1, 0x8b, 0x46}),
    native<&Canvas::stop_drawing>(0x521b90, "stop draw function of canvas", {0x56, 0x8b, 0xf1, 0x57, 0x33}),
    native<&Canvas::round_brush> (0x521bc0, "round brush",                  {0x6a, 0xff, 0x68, 0xeb, 0xa5}),
    native<Canvas::delete_brush> (0x521da0, "delete brush",                 {0x56, 0x8b, 0x74, 0x24, 0x08}),
    // Lists of numbers
    method<delete_object<NumberList>>                                       (0x522ed0, "delete list of numbers", {0x56, 0x8b, 0xf1, 0xe8, 0x48}),
    native<&NumberList::destroy>                                            (0x522f20, "end list of numbers",    {0xc7, 0x01, 0x74, 0xc7, 0x55}),
    native<static_cast<int32_t (NumberList::*)(uint32_t)>(&NumberList::add)>(0x522f40, "add number",             {0x53, 0x8b, 0xd9, 0x56, 0xb9}),
    // Windows
    method<delete_window_object>(0x52e9b0, "delete window", {0x56, 0x8b, 0xf1, 0xe8, 0x38}),
    free_arguments(0x52f080, "print text of an element", {0x8b, 0x4c, 0x24, 0x0c, 0x81}, print_text),
    method<tell<Kind{}, Message::GetPictures>>                (0x52f0d0, "pictures of an element",        {0x8b, 0x44, 0x24, 0x04, 0x6a}),
    method<add_button>                                        (0x52f5b0, "add button",                    {0x6a, 0xff, 0x68, 0xab, 0xaa}),
    method<add_text_button>                                   (0x52f690, "add text button",               {0x6a, 0xff, 0x68, 0xcb, 0xaa}),
    method<set_button_colours>                                (0x52f750, "set colours of a text button",  {0x8b, 0x44, 0x24, 0x08, 0x56}),
    method<set_button_format>                                 (0x52f7a0, "set format of a text button",   {0x83, 0xec, 0x10, 0x66, 0x8b}),
    method<set_state<Kind::TextButton>>                       (0x52f800, "set state of a text button",    {0x8b, 0x44, 0x24, 0x08, 0x6a}),
    method<tell_data<Kind::TextButton, Message::SetText>>     (0x52f830, "set text of a text button",     {0x8b, 0x44, 0x24, 0x08, 0x8b}),
    native<&Window::add_text>                                 (0x52f850, "add text",                      {0x6a, 0xff, 0x68, 0xeb, 0xaa}),
    method<tell_value<Kind::Text, Message::SetColour>>        (0x52f910, "set colour of a text",          {0x8b, 0x44, 0x24, 0x08, 0x8b}),
    method<tell<Kind::Text, Message::GetFont>>                (0x52f930, "font of a text",                {0x8b, 0x44, 0x24, 0x04, 0x6a}),
    method<tell<Kind::Text, Message::GetLines>>               (0x52f950, "lines of a text",               {0x8b, 0x44, 0x24, 0x04, 0x6a}),
    method<tell<Kind::Text, Message::GetHeight>>              (0x52f970, "height of a text",              {0x8b, 0x44, 0x24, 0x04, 0x6a}),
    method<tell_value<Kind::Text, Message::SetFirstLine>>     (0x52f990, "set first line of a text",      {0x8b, 0x44, 0x24, 0x08, 0x8b}),
    method<tell_data<Kind::Text, Message::SetText>>           (0x52f9b0, "set text",                      {0x8b, 0x44, 0x24, 0x08, 0x8b}),
    method<set_text_format>                                   (0x52f9d0, "set format of a text",          {0x83, 0xec, 0x10, 0x66, 0x8b}),
    method<tell_value<Kind::Text, Message::SetVertical>>      (0x52fa20, "set vertical place of a text",  {0x8b, 0x44, 0x24, 0x08, 0x8b}),
    native<&Window::add_input>                                (0x52fa40, "add input",                     {0x6a, 0xff, 0x68, 0x0b, 0xab}),
    method<tell_value<Kind::Input, Message::SetAllowed>>      (0x52fb00, "set characters of an input",    {0x8b, 0x44, 0x24, 0x08, 0x8b}),
    method<tell<Kind::Input, Message::GetAllowed>>            (0x52fb20, "characters of an input",        {0x8b, 0x44, 0x24, 0x04, 0x6a}),
    method<tell_value<Kind::Input, Message::SetColour>>       (0x52fb40, "set colour of an input",        {0x8b, 0x44, 0x24, 0x08, 0x8b}),
    method<tell_value<Kind::Input, Message::SetActiveColour>> (0x52fb60, "set active colour of an input", {0x8b, 0x44, 0x24, 0x08, 0x8b}),
    method<tell_value<Kind::Input, Message::SetHoverColour>>  (0x52fb80, "set hover colour of an input",  {0x8b, 0x44, 0x24, 0x08, 0x8b}),
    method<tell_value<Kind::Input, Message::SetCursorColour>> (0x52fba0, "set cursor colour of an input", {0x8b, 0x44, 0x24, 0x08, 0x8b}),
    method<tell_data<Kind::Input, Message::SetText>>          (0x52fbc0, "set text of an input",          {0x8b, 0x44, 0x24, 0x08, 0x8b}),
    method<tell<Kind::Input, Message::GetText>>               (0x52fbe0, "text of an input",              {0x8b, 0x44, 0x24, 0x04, 0x6a}),
    method<add_slider>                                        (0x52fc00, "add slider",                    {0x6a, 0xff, 0x68, 0x2b, 0xab}),
    method<tell_data<Kind::Slider, Message::SetColours>>      (0x52fcc0, "set colours of a slider",       {0x8b, 0x44, 0x24, 0x08, 0x8b}),
    method<tell_value<Kind::Slider, Message::SetFollowing>>   (0x52fce0, "set following of a slider",     {0x8b, 0x44, 0x24, 0x08, 0x8b}),
    method<set_range>                                         (0x52fd00, "set range of a slider",         {0x53, 0x8b, 0x5c, 0x24, 0x0c}),
    method<tell_both<Kind::Slider, Message::SetValue>>        (0x52fd70, "set value of a slider",         {0x8b, 0x44, 0x24, 0x0c, 0x8b}),
    method<tell_data<Kind::Slider, Message::GetValue>>        (0x52fd90, "value of a slider",             {0x8b, 0x44, 0x24, 0x08, 0x8b}),
    method<tell_both<Kind::Slider, Message::AttachText>>      (0x52fdb0, "attach text to a slider",       {0x8b, 0x44, 0x24, 0x0c, 0x8b}),
    method<find_or_report>                                    (0x52fef0, "find element or report",        {0x56, 0x57, 0x8b, 0x7c, 0x24}),
    method<find>                                              (0x52ff20, "find element",                  {0x8b, 0x44, 0x24, 0x04, 0x50}),
    method<kind_of>                                           (0x52ff30, "kind of an element",            {0x8b, 0x44, 0x24, 0x04, 0x50}),
    method<set_state<Kind::Button>>                           (0x52ff50, "set state of a button",         {0x8b, 0x44, 0x24, 0x08, 0x6a}),
    method<set_repeating>                                     (0x52ff80, "make button repeat",            {0x8b, 0x44, 0x24, 0x04, 0x6a}),
    native<&Window::notify>                                   (0x5301c0, "notify window",                 {0x8b, 0x41, 0x48, 0x85, 0xc0}),
    native<&Window::insert>                                   (0x530f80, "add element",                   {0x53, 0x8b, 0xd9, 0x55, 0x56}),
    native<&Window::remove>                                   (0x5311a0, "remove element",                {0x53, 0x56, 0x8b, 0xf1, 0x57}),
    method<count_elements>                                    (0x5312e0, "count elements",                {0x8b, 0x81, 0xf0, 0x00, 0x00}),
    method<element_at_position>                               (0x5312f0, "element at a position",         {0x8b, 0x44, 0x24, 0x04, 0x85}),
    method<find>                                              (0x5313d0, "find element",                  {0x8b, 0x44, 0x24, 0x04, 0x56}),
    native<&Window::put>                                      (0x531400, "move element of a window",      {0x56, 0x8b, 0xf1, 0x8b, 0x86}),
    native<&Window::set_feels_mouse>                          (0x531470, "let element feel the mouse",    {0x8b, 0x44, 0x24, 0x04, 0x56}),
    method<position>                                          (0x5314a0, "position of an element",        {0x8b, 0x44, 0x24, 0x04, 0x56}),
    method<area_of>                                           (0x5314f0, "area of an element",            {0x8b, 0x44, 0x24, 0x04, 0x56}),
    method<size_of>                                           (0x531570, "size of an element",            {0x8b, 0x44, 0x24, 0x04, 0x56}),
    method<lock_or_unlock>                                    (0x531620, "lock or unlock element",        {0x8b, 0x44, 0x24, 0x04, 0x56}),
    method<lock>                                              (0x531670, "lock element",                  {0x8b, 0x44, 0x24, 0x04, 0x56}),
    method<show>                                              (0x5316b0, "show element",                  {0x8b, 0x44, 0x24, 0x04, 0x56}),
    method<show_or_hide>                                      (0x5316f0, "show or hide element",          {0x8b, 0x44, 0x24, 0x04, 0x56}),
    native<&Window::hide_now>                                 (0x531740, "hide element at once",          {0x8b, 0x44, 0x24, 0x04, 0x56}),
    method<is_visible>                                        (0x531780, "is an element visible",         {0x8b, 0x44, 0x24, 0x04, 0x56}),
    method<add_sprite>                                        (0x5317b0, "add sprite",                    {0x6a, 0xff, 0x68, 0x6b, 0xab}),
    native<&Window::add_picture>                              (0x531850, "add picture",                   {0x64, 0xa1, 0x00, 0x00, 0x00}),
    native<&Window::set_picture>                              (0x531910, "set picture",                   {0x83, 0xec, 0x44, 0x8d, 0x44}),
    method<tell_value<Kind::Picture, Message::SetTurn>>       (0x531960, "turn picture",                  {0x8b, 0x44, 0x24, 0x08, 0x8b}),
    method<sprite_of>                                         (0x531980, "sprite of a picture",           {0x8b, 0x44, 0x24, 0x04, 0x6a}),
    method<tell<Kind::Picture, Message::GetPicture>>          (0x5319a0, "picture of an element",         {0x8b, 0x44, 0x24, 0x04, 0x6a}),
    method<add_animation_set>                                 (0x5319c0, "add animation set",             {0x6a, 0xff, 0x68, 0xab, 0xab}),
    method<add_animation>                                     (0x531a50, "add animation",                 {0x6a, 0xff, 0x68, 0xd6, 0xab}),
    method<tell<Kind::Picture, Message::StopAnimation>>       (0x531b50, "stop animation",                {0x8b, 0x44, 0x24, 0x04, 0x6a}),
    method<tell_value<Kind::Picture, Message::StartAnimation>>(0x531b70, "start animation",               {0x8b, 0x44, 0x24, 0x08, 0x8b}),
    method<tell_data<Kind::Picture, Message::GetContent>>     (0x531b90, "content of a picture",          {0x8b, 0x44, 0x24, 0x08, 0x8b}),
    method<add_film>                                          (0x531bb0, "add film",                      {0x6a, 0xff, 0x68, 0xeb, 0xab}),
    method<tell_value<Kind::Picture, Message::StartFilm>>     (0x531c40, "start film",                    {0x8b, 0x44, 0x24, 0x08, 0x8b}),
    method<add_canvas>                                        (0x531c60, "add canvas",                    {0x6a, 0xff, 0x68, 0x0b, 0xac}),
    method<tell<Kind::Canvas, Message::GetContent>>           (0x531cf0, "content of a canvas",           {0x8b, 0x44, 0x24, 0x04, 0x6a}),
    native<&Window::put_at>                                   (0x531d10, "put element at a position",     {0x8b, 0x44, 0x24, 0x04, 0x53}),
    method<to_outside>                                        (0x531dd0, "to outside",                    {0x8b, 0x44, 0x24, 0x04, 0x8b}),
    method<to_inside>                                         (0x531df0, "to inside",                     {0x8b, 0x44, 0x24, 0x04, 0x8b}),
    native<&Window::set_hint>                                 (0x531f50, "set hint",                      {0x8b, 0x44, 0x24, 0x04, 0x56}),
    native<&Window::clear_hint>                               (0x531f80, "clear hint",                    {0x8b, 0x44, 0x24, 0x04, 0x56}),
    native<&Window::set_help>                                 (0x531fb0, "set help",                      {0x8b, 0x44, 0x24, 0x04, 0x56}),
    method<redraw>                                            (0x5321f0, "redraw part of a window",       {0x8b, 0x44, 0x24, 0x04, 0x53}),
    method<set_end_function>                                  (0x532310, "set end function",              {0x8b, 0x44, 0x24, 0x04, 0x8b}),
    free_arguments(0x532330, "add group of ids", {0x6a, 0xff, 0x68, 0x2b, 0xac}, add_group_of),
    method<add_group>             (0x532400, "add group",     {0x6a, 0xff, 0x68, 0x4b, 0xac}),
    native<&Window::remove_group> (0x5324c0, "remove group",  {0x53, 0x8b, 0x5c, 0x24, 0x08}),
    native<&Window::remove_groups>(0x532520, "remove groups", {0x51, 0x55, 0x8b, 0xa9, 0x58}),
    native<&Window::add_hotkey>   (0x532a30, "add hot key",   {0x53, 0x55, 0x56, 0x57, 0x8b}),
    // The menu system: windows
    native<&MenuSystem::drop_background>(0x5238c0, "drop background",         {0x56, 0x8b, 0xf1, 0x8b, 0x86}),
    native<&MenuSystem::set_background> (0x523900, "set background",          {0x56, 0x8b, 0xf1, 0xe8, 0xb8}),
    method<open_plain>                  (0x523ad0, "open window",             {0x6a, 0xff, 0x68, 0x1b, 0xa7}),
    method<open_with_sprite>            (0x523bb0, "open window with sprite", {0x6a, 0xff, 0x68, 0x3b, 0xa7}),
    method<open_with_image>             (0x523c90, "open window with image",  {0x6a, 0xff, 0x68, 0x5b, 0xa7}),
    native<&MenuSystem::show>           (0x523d60, "show window",             {0x83, 0xec, 0x10, 0x53, 0x8b}),
    native<&MenuSystem::take_screen>    (0x523de0, "take screen",             {0x56, 0x8b, 0xf1, 0x8b, 0x8e}),
    native<&MenuSystem::hide>           (0x523f10, "hide window",             {0x83, 0xec, 0x10, 0x55, 0x8b}),
    native<&MenuSystem::draw>           (0x523fe0, "draw windows",            {0x83, 0xec, 0x20, 0x53, 0x8b}),
    native<number_of>                   (0x5260e0, "number of a window",      {0x8b, 0x44, 0x24, 0x04, 0x85}),
    native<&MenuSystem::draw_if_changed>(0x526100, "draw if changed",         {0x56, 0x8b, 0xf1, 0x57, 0x83}),
    method<load_box_border>             (0x526480, "load border of boxes",    {0x6a, 0xff, 0x68, 0x9e, 0xa7}),
    method<box_style>                   (0x526590, "style of boxes",          {0x8d, 0x81, 0x88, 0x02, 0x00}),
    native<&MenuSystem::close>          (0x526700, "close window",            {0x53, 0x55, 0x56, 0x8b, 0xf1}),
    free_arguments(0x526830, "answer box", {0x8b, 0x44, 0x24, 0x0c, 0x48}, answer_box),
    free_arguments(0x526870, "tell player", {0x8b, 0x4c, 0x24, 0x08, 0x81}, tell_player),
    free_arguments(0x5268c0, "ask player", {0x81, 0xec, 0xc4, 0x00, 0x00}, ask),
    method<set_modal>                 (0x526cf0, "set modal window",           {0x8b, 0x44, 0x24, 0x04, 0x89}),
    method<end_modal>                 (0x526d00, "end modal window",           {0xc7, 0x81, 0x28, 0x02, 0x00}),
    method<set_clearing>              (0x526d10, "set clearing of the screen", {0x8b, 0x44, 0x24, 0x04, 0xc7}),
    method<changed_values>            (0x526d30, "part has changed",           {0x8b, 0x81, 0xa4, 0x01, 0x00}),
    native<&MenuSystem::changed_part> (0x526dc0, "rectangle has changed",      {0x8b, 0x91, 0xa4, 0x01, 0x00}),
    native<&MenuSystem::changed_whole>(0x526e50, "everything has changed",     {0xc7, 0x05, 0x08, 0x45, 0x58}),
    native<&MenuSystem::put_to_back>  (0x527ee0, "put window to the back",     {0x51, 0x56, 0x8b, 0xf1, 0x8b}),
    native<&MenuSystem::put_to_front> (0x527f80, "put window to the front",    {0x51, 0x53, 0x56, 0x8b, 0xf1}),
    method<find_window>               (0x528040, "find window",                {0x56, 0x8b, 0xb1, 0x3c, 0x02}),
    // The menu system: pictures, fonts, hints and the cursor
    method<load_font>                        (0x527090, "load font",               {0x81, 0xec, 0x08, 0x02, 0x00}),
    native<&MenuSystem::release_font>        (0x5271d0, "release font",            {0x56, 0x8b, 0xb1, 0xc4, 0x82}),
    native<&MenuSystem::drop_fonts>          (0x527250, "drop fonts",              {0x53, 0x8b, 0xd9, 0x56, 0x8b}),
    native<&MenuSystem::show_hint>           (0x5272f0, "show hint",               {0x56, 0x8b, 0xf1, 0x8b, 0x8e}),
    method<set_hint_font>                    (0x5272a0, "set font of hints",       {0x8b, 0x44, 0x24, 0x04, 0x8b}),
    method<hint_font>                        (0x52e8e0, "font of hints",           {0x8b, 0x41, 0x18, 0xc3, 0x90}),
    method<set_hint_place>                   (0x5272d0, "set place of hints",      {0x8b, 0x44, 0x24, 0x04, 0x8b}),
    method<load_picture>                     (0x527580, "load picture",            {0x64, 0xa1, 0x00, 0x00, 0x00}),
    method<release_picture>                  (0x5277d0, "release picture",         {0x56, 0x8b, 0xf1, 0x8b, 0x4c}),
    native<&MenuSystem::drop_unused_pictures>(0x527850, "drop unused pictures",    {0x83, 0xec, 0x0c, 0x53, 0x8b}),
    method<load_cursor>                      (0x527950, "load cursor",             {0x64, 0xa1, 0x00, 0x00, 0x00}),
    method<show_cursor>                      (0x527a10, "show cursor",             {0x8b, 0x44, 0x24, 0x04, 0x85}),
    native<&MenuSystem::drop_cursor>         (0x527a50, "drop cursor",             {0x56, 0x8b, 0xf1, 0x8b, 0x8e}),
    method<turn_cursor>                      (0x527a80, "turn cursor",             {0x8b, 0x44, 0x24, 0x08, 0x8b}),
    method<cursor_turned>                    (0x527aa0, "direction of the cursor", {0x8b, 0x89, 0x10, 0x83, 0x00}),
    method<cursor_is_checkered>              (0x527ab0, "is the cursor checkered", {0x8b, 0x81, 0x10, 0x83, 0x00}),
    method<cursor_position>                  (0x527ad0, "position of the cursor",  {0x8b, 0x81, 0x10, 0x83, 0x00}),
    method<create_cursor>                    (0x51e9d0, "create cursor",           {0x8b, 0x54, 0x24, 0x04, 0x8b}),
    method<erase_cursor>                     (0x51eb50, "erase cursor",            {0x83, 0xec, 0x08, 0x56, 0x8b}),
    method<draw_cursor>                      (0x51ebf0, "draw cursor",             {0x64, 0xa1, 0x00, 0x00, 0x00}),
    // The menu system: input and messages
    method<give_keyboard>           (0x524fd0, "give keyboard",           {0x53, 0x8b, 0x5c, 0x24, 0x08}),
    method<run_once>                (0x525a10, "run once",                {0x83, 0xec, 0x10, 0x53, 0x55}),
    native<&MenuSystem::post>       (0x525bc0, "post",                    {0x51, 0x53, 0x55, 0x56, 0x8b}),
    method<add_input>               (0x525cf0, "add input message",       {0x83, 0xec, 0x10, 0x53, 0x55}),
    method<process>                 (0x525fd0, "process input message",   {0x8b, 0x44, 0x24, 0x04, 0x56}),
    method<set_handler>             (0x527940, "set handler of the game", {0x8b, 0x44, 0x24, 0x04, 0x89}),
    method<set_sound>               (0x5281f0, "set sound function",      {0x8b, 0x44, 0x24, 0x04, 0x89}),
    method<set_mouse>               (0x527e20, "set mouse",               {0x83, 0xec, 0x08, 0x8b, 0x44}),
    method<drop_input>              (0x528090, "drop input",              {0x55, 0x8b, 0x6c, 0x24, 0x08}),
    native<&MenuSystem::drop_events>(0x528160, "drop events",             {0x56, 0x8b, 0xf1, 0x57, 0x8d}),
    method<tell_game>               (0x528190, "tell game",               {0x8b, 0x81, 0x04, 0x83, 0x00}),
};
} // namespace

std::span<const Replacement> toolkit_functions() { return kFunctions; }
void connect_toolkit() {
    set_ports(g_ports);
    connect_films();
}
void install_toolkit() {
    connect_toolkit();
    install(kFunctions);
    for (Seam* const s : {&g_add, &g_move, &g_position, &g_area, &g_line, &g_fill, &g_bake, &g_bullet, &g_erase_cursor, &g_draw_cursor, &g_process,
        &g_draw_if_changed}) s->connect();
}
} // namespace pc2::port
