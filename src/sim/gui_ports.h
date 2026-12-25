#pragma once
#include <cstring>
#include <initializer_list>
#include "sim/changed_area.h"
#include "sim/object.h"
#include "sim/sprite.h"

namespace pc2::sim {
struct Lock;
struct Archives;
struct AnimationSet;
}
namespace pc2::sim::gui {
struct Element;
struct Window;
struct MenuSystem;
using Colour = uint32_t;                        // 0xbbggrr
using Pixel = uint16_t;

// What drawing goes to: memory of 16-bit pixels with a clipping rectangle.
struct Context : Object {
    int32_t& clip_left() { return field<int32_t>(0x04); }
    int32_t& clip_right() { return field<int32_t>(0x08); }
    int32_t& clip_top() { return field<int32_t>(0x0c); }
    int32_t& clip_bottom() { return field<int32_t>(0x10); }
    uint16_t& width() { return field<uint16_t>(0x1a); }
    uint16_t& height() { return field<uint16_t>(0x1c); }
    int32_t& row_pixels() { return field<int32_t>(0x20); }
    Ptr<Pixel>& pixels() { return field<Ptr<Pixel>>(0x28); }
    Rect clip() { return {clip_left(), clip_top(), clip_right(), clip_bottom()}; }
};
struct Font : Object {
    int32_t& line_height() { return field<int32_t>(0x9b0); }
    int32_t& ascent() { return field<int32_t>(0x9b4); }
    int32_t& align() { return field<int32_t>(0x9c4); }      // of the text drawn next
};
// A picture without transparency, as large as the screen for example.
struct Image : Object {
    int32_t& width() { return field<int32_t>(0x04); }
    int32_t& height() { return field<int32_t>(0x08); }
};

// Drawing, which has a part of its own. destroy() takes null, like delete.
class Drawing {
public:
    virtual Context& screen() = 0;                          // the main one; others are copies of it
    virtual Size screen_size() = 0;
    virtual Context* copy(Context&) = 0;
    virtual void destroy(Context*) = 0;
    virtual void draw_on(Context&, Sprite&) = 0;            // from now on
    virtual void set_clip(Context&, const Rect&) = 0;       // within the limits of the context
    virtual void clear_clip(Context&) = 0;
    virtual void clear(Context&) = 0;
    virtual void fill(Context&, const Rect&, Colour) = 0;
    virtual void copy_area(Context& to, const Rect& place, Context& from, int32_t x, int32_t y) = 0; // right and bottom of place: its size
    virtual Pixel pixel(Context&, Colour) = 0;
    virtual void draw_on_screen(Context&) = 0;              // from now on
    virtual void show(Context&) = 0;                        // the picture on the screen is complete
    virtual void show_part(Context&, const Rect&) = 0;      // of the picture on the screen

    virtual Sprite* load_sprite(const char* file, Context&, Archives&, bool& found) = 0; // an unusable sprite when it is not found
    virtual Sprite* new_sprite(int32_t width, int32_t height, uint32_t key, bool has_key = false, bool has_position = false) = 0;
    virtual void destroy(Sprite*) = 0;
    virtual void draw(Sprite&, Context&, int32_t x, int32_t y) = 0;
    virtual void draw_background(Sprite&, Context&, int32_t x, int32_t y) = 0;   // of a window
    virtual void draw_element(Sprite&, Context&, int32_t x, int32_t y) = 0;      // of a picture element
    virtual void fill(Sprite&, uint32_t pixel) = 0;
    virtual void make_transparent(Sprite&) = 0;             // fills it with its transparent pixel
    virtual uint32_t transparent_pixel(Sprite&) = 0;
    virtual void set_transparent_pixel(Sprite&, uint32_t) = 0;
    virtual Pixel* pixels(Sprite&) = 0;
    virtual bool hit(Sprite&, int32_t x, int32_t y) = 0;    // is there an opaque pixel?
    virtual void turn(Sprite&, uint32_t eighths) = 0;
    virtual void make_checkered(Sprite&) = 0;
    virtual void take_from(Sprite&, Context&, int32_t x, int32_t y) = 0; // what lies under it

    virtual Font* load_font(const char* file, Context&, Archives&) = 0;          // null: no such file
    virtual void destroy(Font*) = 0;
    virtual int32_t width(Font&, const char* text) = 0;
    virtual int32_t width(Font&, uint8_t character) = 0;    // 0: the font does not have it
    virtual int32_t first_width(Font&) = 0;                 // of the first character that it has
    virtual void set_position(Font&, int32_t x, int32_t y, int32_t align) = 0;
    virtual void move_to(Font&, int32_t x, int32_t y) = 0;
    virtual Point position(Font&) = 0;
    virtual void set_colour(Font&, Colour) = 0;
    virtual Colour colour(Font&) = 0;
    virtual void draw(Font&, Context&, const char* text) = 0;
    virtual void draw(Font&, Context&, uint8_t character) = 0;
    virtual void wrap(Font&, char* text, int32_t width) = 0; // puts ends of lines into the text

    virtual Image* load_image(const char* file, Context&, Archives&) = 0; // null: no such file
    virtual Image* new_image(int32_t width, int32_t height) = 0;
    virtual void destroy(Image*) = 0;
    virtual void draw(Image&, Context&, int32_t x, int32_t y) = 0;
    virtual void draw_background(Image&, Context&, int32_t x, int32_t y) = 0;    // of a window
    virtual void draw_part(Image&, Context&, const Rect&) = 0; // the same place in both
    virtual void take_from(Image&, Context&, int32_t x, int32_t y) = 0;
    virtual Image* copy_part(Context&, const Rect& place) = 0; // right and bottom: the size
    virtual void clear(Image&) = 0;

    virtual AnimationSet* load_animation(const char* file, Context&, Archives&) = 0; // null: no such file
    virtual void draw(AnimationSet&, Context&, int32_t animation, int32_t x, int32_t y) = 0;
    virtual void destroy(AnimationSet*) = 0;
protected:
    ~Drawing() = default;
};
void set_drawing(Drawing&);
Drawing& drawing();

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
    virtual void create_lock(Lock&, const char* name) = 0;  // null: without a name
    virtual void destroy_lock(Lock&) = 0;

    virtual uint32_t milliseconds() = 0;
    virtual int64_t counter() = 0;                          // MenuSystem::counts_per_second
    virtual int64_t counts_per_second() = 0;
    virtual void nap() = 0;
    virtual void wait_for_input(uint32_t ms) = 0;           // or until there is some
    virtual bool is_ending() = 0;                           // the whole program
    virtual void end_program() = 0;

    // Functions of the window system that others watch, so they are always called this way: src/mirror, the wide screen...
    virtual uint32_t open_window(MenuSystem&, int32_t x, int32_t y, const char* sprite_file, uint32_t handler) = 0; // MenuSystem::open()
    virtual void add(Window&, Element*, int32_t id) = 0;    // Window::add()
    virtual bool move(Window&, int32_t id, int32_t x, int32_t y) = 0; // Window::move()
    virtual bool position(Window&, int32_t id, int32_t& x, int32_t& y) = 0; // Window::position(); the wide screen moves elements
    virtual bool area_of(Window&, int32_t id, Rect&) = 0;   // Window::area_of()
    virtual void bake(struct Slider&) = 0;                  // Slider::bake()
    virtual void draw_line(struct Canvas&, Point from, Point to, const struct Brush&) = 0; // Canvas::line()
    virtual void draw_bullet(Context&, int32_t x, int32_t y, int32_t radius, Colour) = 0; // draw_bullet()
    virtual void show_frame(struct PictureElement&) = 0;    // decodes a film's frame, shows it and goes to the next one
    virtual bool erase_cursor(struct Cursor&, Context&, Rect& place) = 0;                   // Cursor::erase()
    virtual void draw_cursor(struct Cursor&, Context&) = 0; // Cursor::draw()
    virtual bool draw_cursor(struct Cursor&, Context&, Point mouse, Rect& changed) = 0;
    virtual void process(MenuSystem&, const struct InputMessage&) = 0;                      // MenuSystem::process()
    virtual void draw_if_changed(MenuSystem&) = 0;          // MenuSystem::draw_if_changed()

    // The screen
    virtual void present(MenuSystem&) = 0;                  // MenuSystem::present()
    virtual bool begin_picture(MenuSystem&) = 0;            // MenuSystem::begin_picture()
    virtual void receive_messages(MenuSystem*) = 0;         // of the system, from now on: MenuSystem::receive(). null: nobody
    virtual void put_mouse(MenuSystem&, Point) = 0;
    virtual Point to_window(MenuSystem&, Point screen) = 0;
    virtual int32_t& has_focus() = 0;                       // the user works with the game and not with another program
    virtual bool merges_only_moves() = 0;                   // of the mouse; the original lost presses of buttons

    // Memory that original code can read
    virtual Mouse& mouse() = 0;
    virtual Point& window_click() = 0;                      // where a window without an element was hit
    virtual Point& game_click() = 0;
    virtual uint32_t share(const void*, uint32_t bytes) = 0; // address of a copy, until the next one
    uint32_t share_text(const char* text) { return share(text, uint32_t(std::strlen(text) + 1)); }
    template <class T> uint32_t share(const T& t) { return share(&t, sizeof t); }

    virtual uint32_t call(uint32_t function, std::initializer_list<uint32_t> arguments) = 0; // original code: a window's handler for example
    virtual uint32_t box_handler() = 0;                     // address of MenuSystem::answer_box()
    [[gnu::format(printf, 2, 3)]] virtual void report(const char* problem, ...) = 0; // to the authors; the player does not see it
protected:
    ~Ports() = default;
};
void set_ports(Ports&);
Ports& ports();
} // namespace pc2::sim::gui
