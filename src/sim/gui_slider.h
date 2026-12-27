#pragma once
#include "sim/gui_element.h"

namespace pc2::sim::gui {
// A track with a coloured bar and one or two thumbs; without thumbs a bar that only shows a value.
struct Slider : Element {
    static constexpr int32_t kTrack = -1;                   // as hovered_thumb and held_thumb, where 1 and 2 are the thumbs
    enum class Look : int32_t { Plain, Held, Hover };

    int32_t style;                                          // 0: with thumbs
    int32_t reversed;                                       // the coloured part goes from the thumb to the end
    int32_t whole;                                          // the colours always fill the track
    int32_t held_thumb;
    int32_t track_x, track_y;                               // everything here is relative to the window
    int32_t track_right, track_bottom;
    int32_t middle_x, middle_y;
    int32_t end_x, end_y;
    int32_t thumb_x, thumb_y;                               // how far a thumb's sprite begins before its position
    int32_t values[2];
    int32_t first, last;                                    // at the ends; first may be the larger one
    int32_t lowest, highest;                                // allowed values, in the order of first and last
    int32_t colour_length, colour_start;                    // the part of the track that can be coloured
    int32_t thumb_width, thumb_height;
    int32_t length;
    Ptr<Element> text;                                      // shows the value
    Ptr<char> text_format;
    int32_t vertical;
    int32_t follows;
    int32_t bar_length;                                     // = length
    int32_t hovered_thumb;
    int32_t step;                                           // for clicks beside the thumb; negative: a twentieth of the whole
    Colour colours[3];                                      // at the beginning, in the middle, at the end; the second can be kBetween
    PictureRef bar_pictures[3], track_pictures[3];          // beginning, middle, end
    PictureRef unused_278[3];                               // no code touches them
    Ptr<Sprite> bar;                                        // the coloured one, made by bake()
    PictureRef thumbs[2][3];                                // by Look
    int32_t thumb_places_x[2], thumb_places_y[2];           // relative to x and y
    int32_t offset_x, offset_y;                             // of the track from x and y
    static constexpr Colour kBetween = 0xff000000;

    void create(int32_t id, int32_t style, int32_t x, int32_t y, int32_t length, const char* file, bool vertical, Window&);
    void destroy();
    void draw(Surface&, int32_t dx, int32_t dy);
    uint32_t message(Message, int32_t value, uint32_t data);
    bool hit(int32_t dx, int32_t dy);
    void bake();
private:
    enum class Towards : int32_t { Unknown = -1, Last, First, Reached };
    static inline Towards g_towards = Towards::Unknown;     // while the track is held
    bool has_thumbs() const { return bool(thumbs[0][0].sprite); }
    bool has_two_thumbs() const { return bool(thumbs[1][0].sprite); }
    Size cross_and_length(Size) const;                      // width: across the slider, height: along it
    void fit_thumbs();
    void place_track();
    void draw_bar(Surface&, int32_t dx, int32_t dy, const int32_t (&pixels)[2]);
    void draw_track(Surface&, int32_t dx, int32_t dy);
    void draw_thumbs(Surface&, int32_t dx, int32_t dy, const int32_t (&pixels)[2]);
    uint32_t press();
    uint32_t release(const Point& mouse);
    int32_t pixels_of(int32_t value) const;
    void set_value(int32_t value, int32_t thumb);
    uint32_t drag(const Point& mouse);
    void step_by(Towards);
    void repeat();
    void set_thumbs(int32_t count);
    void attach_text(int32_t id, const char* format);
};
static_assert(sizeof(Slider) == 0x4f8);
} // namespace pc2::sim::gui
