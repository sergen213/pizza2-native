#pragma once
#include "sim/gui_element.h"

namespace pc2::sim::gui {
// A line that the player types into.
struct Input : Element {
    enum class Allowed : int32_t { All, SignedNumber, Digits, FileName, FileNameWithExtension };
    static constexpr int32_t kCursorUnknown = kNoWhere;
    // Keys that are not characters, as the window system numbers them.
    enum : int32_t { kTab = 9, kEnter = 13, kEscape = 27, kBackspace = 300, kHome = 302, kLeft = 305, kRight = 307, kEnd = 308, kInsert = 311, kDelete = 312 };
    static constexpr uint32_t kDoubleClickMs = 300;

    Ptr<Font> font;
    Allowed allowed;
    Colour colour, hover_colour, active_colour, cursor_colour;
    Ptr<char> text, text_before;
    int32_t active;                                         // the keyboard belongs to it
    int32_t room;                                           // for characters
    int32_t inserts;                                        // otherwise it overwrites
    int32_t cursor;
    int32_t text_width;                                     // the text has to be narrower
    Rect cursor_area;                                       // on the screen; left = kCursorUnknown: compute it
    int32_t all_selected;                                   // the next character replaces everything

    bool create(int32_t id, int32_t x, int32_t y, const char* font_file, const char* text, int32_t width, Window&); // false: no such font
    void destroy();
    void draw(Context&, int32_t dx, int32_t dy);
    uint32_t message(Message, int32_t value, uint32_t data);
private:
    static inline uint32_t g_last_press = 0;                // on any field, to recognise double clicks
    void set_text(const char*);
    void erase_all();
    void set_cursor(const Point& mouse);
    uint32_t press(const Point&);
    uint32_t finish_key(int32_t key);
    bool type(int32_t key);
    bool is_allowed(int32_t character) const;
    bool put(int32_t character);
    void edit(int32_t key);
    void find_cursor(int32_t x, int32_t y);
};
static_assert(sizeof(Input) == 0x9c);
} // namespace pc2::sim::gui
