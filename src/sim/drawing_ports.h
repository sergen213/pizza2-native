#pragma once
#include "sim/image.h"
#include "sim/lock.h"

namespace pc2::sim {
struct AnimationSet;
struct Archives;
struct Company;
struct Font;
struct Map;
struct Palette;
struct Picture;
struct Sprite;
struct SpriteLibrary;
struct Surface;

// What drawing needs from the display and from the rest of the game.
class DrawingPorts {
public:
    // The display
    virtual Surface& display_surface() = 0;         // the parent of all others
    virtual Size screen() = 0;
    virtual void unlock_display(Surface&) = 0;
    virtual void release_display(Surface&) = 0;

    virtual Lock& sprite_lock() = 0;                // loading of pixels
    virtual int32_t& daylight() = 0;                // 0 to 255; 248 in rooms

    // The view of a map
    virtual Size view_size() = 0;                   // of the buffer, so larger when the view is zoomed out
    virtual int32_t zoom() = 0;                     // 0 to 2: every pixel of the buffer is shown, or every second or fourth one
    virtual Ptr<ChangedArea>& changed_area() = 0;   // null before the first view
    virtual int32_t& shows_ghost() = 0;             // a piece of furniture where it would be put
    virtual Rect& ghost_area() = 0;                 // where it was drawn last; right = -1: nowhere
    virtual int32_t decoration_chance() = 0;        // in 10000, that a resting animation starts when it is drawn
    virtual Ptr<Sprite>& person_shadow() = 0;       // may be null
    virtual Ptr<Sprite>* range_dots(bool outer) = 0; // [kRangeColours]
    static constexpr int32_t kRangeColours = 8;
    virtual int32_t colour_of(Company&) = 0;
    virtual void draw_ranges(Map&, Surface&, const Rect& clip) = 0; // of the company's branches
    virtual void city_picture_name(char (&name)[256]) = 0;

    // Loading
    virtual void show_progress(int32_t done, int32_t count) = 0; // done = 0 begins
    virtual AnimationSet* load_animations(Archives&, const char* file) = 0;

    // The rest of this file leads back to functions of the same name in src/sim. They are the ones that the high-resolution pictures
    // (src/mirror) and the wide view (src/game) watch or change, so native code must not call them directly.
    virtual void draw(Image&, Surface&, const uint8_t* data, const uint16_t* colours, int32_t x, int32_t y, int32_t width_bytes, int32_t height) = 0;
    virtual void draw_in_view(Image&, Surface&, ChangedArea&, const uint8_t* data, const uint16_t* colours, int32_t x, int32_t y, uint8_t light) = 0;
    virtual void draw_figure(Image&, Surface&, const uint8_t* data, const uint16_t* colours, int32_t x, int32_t y, Image::Figure, uint32_t outline) = 0;
    virtual void draw_letter(Font&, Surface&, const uint8_t* data, int32_t half_pixels, int32_t height, int32_t left, int32_t top) = 0;
    virtual void turn_to(Sprite&, int32_t how) = 0;
    virtual void compose(SpriteLibrary&) = 0;
    virtual void draw_picture_ground(Picture&, Surface&, ChangedArea&, int32_t from_x, int32_t from_y) = 0;
    virtual void draw_room_ground(Sprite&, Surface&, ChangedArea&, int32_t x, int32_t y) = 0;
    virtual void bake_ground(Map&, const Rect* part) = 0;
    virtual void darken_ground(Map&, Picture& shadows) = 0;
    virtual void left_corner(Map&, Rect&, int32_t& column, int32_t& row) = 0; // the cell there; may change the rectangle
    virtual void right_corner(Map&, const Rect&, int32_t& column, int32_t& row) = 0;
    virtual void recolour(Palette&, int32_t variant) = 0;                   // the table of colours, from those of the file
protected:
    ~DrawingPorts() = default;
};
void set_drawing_ports(DrawingPorts&);
DrawingPorts& drawing_ports();
} // namespace pc2::sim
