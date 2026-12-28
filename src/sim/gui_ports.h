#pragma once
// What the window system needs from the outside.
#include <cstring>
#include <initializer_list>
#include "sim/drawing_ports.h"
#include "sim/font.h"
#include "sim/sprite.h"
#include "sim/surface.h"

namespace pc2::sim {
struct Lock;
struct Archives;
struct AnimationSet;
struct Picture;
}
namespace pc2::sim::gui {
using sim::Font;
struct Element;
enum class Note : int32_t;
struct Window;
struct MenuSystem;
struct Canvas;                                              // of this namespace; the renderer has a class of the same name
struct Brush;
struct Slider;
struct PictureElement;
struct Cursor;
struct InputMessage;
using Colour = uint32_t;                        // 0xbbggrr
using Pixel = uint16_t;

// What the mouse does, for elements and handlers of windows, which get its address.
struct Mouse {
    Point at;
    Point moved;                                            // since the last message
    uint32_t keys;                                          // of Windows: MK_LBUTTON...
    int32_t is_held;                                        // by an element
};

// Everything else that the window system needs.
class Ports {
public:
    virtual uint32_t list_vtable() = 0;
    virtual uint32_t element_vtable(int32_t kind) = 0;
    virtual uint32_t window_vtable() = 0;
    virtual uint32_t menu_vtable() = 0;
    virtual uint32_t tooltip_vtable() = 0;
    virtual Lock& lists_lock() = 0;

    virtual uint32_t milliseconds() = 0;
    virtual int64_t counter() = 0;                          // MenuSystem::counts_per_second
    virtual int64_t counts_per_second() = 0;
    virtual void nap() = 0;
    virtual void wait_for_input(uint32_t ms) = 0;           // or until there is some
    virtual bool is_ending() = 0;                           // the whole program
    virtual void end_program() = 0;

    // Functions of the window system that the high-resolution pictures (src/mirror), the wide screen and the input (src/game) watch or change, so
    // native code must not call past them. The first ones are only for the functions of the same name, which everybody can call: Window::add()...
    virtual void add(Window&, Element*, int32_t id) = 0;
    virtual bool move(Window&, int32_t id, int32_t x, int32_t y) = 0;
    virtual bool position(Window&, int32_t id, int32_t& x, int32_t& y) = 0;
    virtual bool area_of(Window&, int32_t id, Rect&) = 0;
    virtual void draw_line(Canvas&, Point from, Point to, const Brush*) = 0;  // Canvas::line()
    virtual void fill(Canvas&, const Rect&, Colour) = 0;

    virtual void bake(Slider&) = 0;                  // Slider::bake()
    virtual void draw_bullet(Surface&, int32_t x, int32_t y, int32_t radius, Colour) = 0; // draw_bullet()
    virtual void show_frame(PictureElement&) = 0;    // decodes a film's frame, shows it and goes to the next one
    virtual bool erase_cursor(Cursor&, Surface&, Rect& place) = 0;                   // Cursor::erase()
    virtual void draw_cursor(Cursor&, Surface&) = 0; // Cursor::draw()
    virtual bool draw_cursor(Cursor&, Surface&, Point mouse, Rect& changed) = 0;
    virtual void process(MenuSystem&, const InputMessage&) = 0;                      // MenuSystem::process()
    virtual void draw_if_changed(MenuSystem&) = 0;          // MenuSystem::draw_if_changed()
    // The wide screen draws some of these in its own way
    virtual void draw_background(Sprite&, Surface&, int32_t x, int32_t y) = 0;              // of a window
    virtual void draw_background(Picture&, Surface&, int32_t x, int32_t y) = 0;
    virtual void draw_element(Sprite&, Surface&, int32_t x, int32_t y) = 0;                 // of a picture element

    // The screen
    virtual void receive_messages(MenuSystem*) = 0;         // of the system, from now on: MenuSystem::receive(). null: nobody
    virtual void put_mouse(MenuSystem&, Point) = 0;
    virtual Point to_window(MenuSystem&, Point screen) = 0;
    virtual int32_t& has_focus() = 0;                       // the user works with the game and not with another program

    // Memory that original code can read
    virtual Mouse& mouse() = 0;
    virtual Point& window_click() = 0;                      // where a window without an element was hit
    virtual Point& game_click() = 0;
    virtual uint32_t share(const void*, uint32_t bytes) = 0; // address of a copy, until the next one
    uint32_t share_text(const char* text) { return share(text, uint32_t(std::strlen(text) + 1)); }
    template <class T> uint32_t share(const T& t) { return share(&t, sizeof t); }

    virtual uint32_t call(uint32_t function, std::initializer_list<uint32_t> arguments) = 0; // original code: a window's handler for example
    virtual bool is_too_late(Window&, int32_t id, Note) = 0;    // what the window shows is gone: page_subjects.h
    virtual uint32_t box_handler() = 0;                     // address of MenuSystem::answer_box()
    [[gnu::format(printf, 2, 3)]] virtual void report(const char* problem, ...) = 0; // to the authors; the player does not see it
protected:
    ~Ports() = default;
};
void set_ports(Ports&);
Ports& ports();
} // namespace pc2::sim::gui
