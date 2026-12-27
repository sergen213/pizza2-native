#pragma once
#include "sim/gui_element.h"

namespace pc2::sim::gui {
enum class TextVertical : int32_t { Centre = 2, Top = 3, Bottom = 4 };

// A text, plain or with marks: "{HEAD...}{DEF...}{TEXT}..." with fonts, colours and lists. gui_markup.cpp explains them.
struct Text : Element {
    struct Style {                                          // of a text with marks
        static constexpr int kFonts = 10;
        int32_t indent;                                     // of a list
        Colour bullet_colour;
        int32_t bullet_radius;
        Ptr<Font> fonts[kFonts];                            // the first is the text's own
    };
    static_assert(sizeof(Style) == 0x34);

    Ptr<Font> font;
    Colour colour;
    int32_t lines;                                          // with marks: the height in pixels
    int32_t first_line;                                     // that is shown; with marks: in pixels
    int16_t width, height;                                  // 0 or less: as large as the text
    int32_t unused_68;                                      // width to vertical have the form of a Format, of which a text ignores this part
    Font::Align align;
    TextVertical vertical;
    Ptr<char> text;
    int32_t room;                                           // for characters in text
    int32_t has_marks;
    int32_t in_list;                                        // while a text with marks is measured or drawn
    int32_t has_bullet;
    Ptr<Style> style;

    bool create(int32_t id, int32_t x, int32_t y, const char* font_file, const char* text, Window&); // false: no such font
    void destroy();
    void draw(Surface&, int32_t dx, int32_t dy);
    uint32_t message(Message, int32_t value, uint32_t data);

    struct Line { int32_t end, width; Font* tallest; };
private:
    void set_text(const char*);
    void lay_out();
    void change_layout();
    int32_t widest_line();
    void make_style();
    void translate_marks(const char*);
    int32_t flow_marks(Surface*);                           // draws, or only measures without a context; returns the height
    Line measure_marks(Font*, int32_t from, Font::Align&);
};
static_assert(sizeof(Text) == 0x8c);
// Filled circle: the bullet of a list.
void draw_bullet(Surface&, int32_t x, int32_t y, int32_t radius, Colour);
} // namespace pc2::sim::gui
