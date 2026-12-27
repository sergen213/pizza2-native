#pragma once
#include "sim/gui_element.h"
#include "sim/gui_list.h"

namespace pc2::sim::gui {
// What lines are drawn with: a pixel, or a sprite at every point.
struct Brush {
    enum Kind : int32_t { OnePixel = 0, Stamp = 1 };
    Kind kind;
    Ptr<Sprite> sprite;
    int32_t pixel;
};
static_assert(sizeof(Brush) == 12);

// A picture that the window's code draws itself.
struct Canvas : Element {
    int32_t left_held, right_held;
    int32_t unused_5c;                                      // no code touches it
    Ptr<Sprite> sprite;
    Ptr<Sprite> unused_second_sprite;                       // to draw on one while the other is shown; the game never asks for it
    Ptr<Surface> context;                                   // draws on the sprite
    Ptr<Surface> unused_second_context;
    uint32_t draw_function;                                 // of original code: (canvas, argument); returns 0 when it is finished
    uint32_t draw_argument;
    int32_t unused_swap;                                    // the two contexts change places at the next tick
    // Effects that move over the picture of another element. The game never starts one.
    Ptr<Element> unused_effect_element;
    Ptr<Sprite> unused_effect_sprite;                       // its picture
    NumberList unused_effects;
    int32_t unused_effect_is_old;                           // the element has changed
    uint32_t elapsed;                                       // ms since the last redraw by the timer
    static constexpr uint32_t kRedrawMs = 40;

    void create(int32_t id, int32_t x, int32_t y, int32_t width, int32_t height, Window&);
    void destroy();
    void draw(Surface&, int32_t dx, int32_t dy);
    uint32_t message(Message, int32_t value, uint32_t data);
    bool hit(int32_t dx, int32_t dy);
    void tick(uint32_t ms);
    void set_draw_function(uint32_t function, uint32_t argument); // is called again and again
    void stop_drawing();

    void clear();
    Size size() { return sprite->picture(); }
    void line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, const Brush*);    // this and fill() are watched, see Ports; those with _pixels are what they do
    void line_pixels(int32_t x0, int32_t y0, int32_t x1, int32_t y1, const Brush*);
    void line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, Colour);
    void frame(int32_t left, int32_t top, int32_t right, int32_t bottom, Colour);
    void fill(int32_t left, int32_t top, int32_t right, int32_t bottom, Colour); // without the column right, but with the row bottom
    void fill_pixels(int32_t left, int32_t top, int32_t right, int32_t bottom, Colour);
    Brush* round_brush(Colour, int32_t size);               // null for no size
    static void delete_brush(Brush*);
private:
    uint32_t held() const { return uint32_t(left_held | right_held); }
    void plot(int32_t x, int32_t y, const Brush&);
};
static_assert(sizeof(Canvas) == 0xa0);
} // namespace pc2::sim::gui
