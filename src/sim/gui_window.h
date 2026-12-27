#pragma once
#include <span>
#include "sim/gui_element.h"
#include "sim/gui_list.h"

namespace pc2::sim::gui {
// Elements of a window that depend on each other.
struct Group {
    enum class Kind : int32_t {
        OneDown = 0,                                        // of these buttons one is always down, and locked while it is
        OneDownOrNone = 1,
        OneVisible = 2,
        InOrder = 3                                         // the tabulator goes from one input field to the next
    };
    Kind kind;
    NumberList ids;
};
static_assert(sizeof(Group) == 0x18);
struct Hotkey { int32_t id, key; };                         // the key clicks the element

struct Canvas;                                              // not the one of the layouts
struct Window {
    static constexpr int32_t kNoElement = -1;               // as id in a message about the window itself
    static constexpr Colour kNoColour = 0xff000000;
    struct Entry { Ptr<Element> element; int32_t id; };
    enum Border { TopLeft, Top, TopRight, Right, BottomRight, Bottom, BottomLeft, Left, BorderParts };

    uint32_t vtable;
    int32_t number;
    Rect area;                                              // on the screen
    Rect inside;                                            // without the border; elements are placed relative to it
    Rect wanted;
    Rect changed;                                           // has to be drawn again; left = kNoWhere: nothing
    uint32_t handler;                                       // of original code: (window, id, note, value)
    int32_t shown;
    Ptr<Sprite> composed;                                   // background with border, made at the beginning
    PictureRef background;                                  // without a name: the sprite belongs to the window
    PictureRef unused_tile_overlay;                         // drawn over the tiles, see unused_tiles
    Ptr<Surface> context;                                   // draws on composed
    int32_t changed_all;
    int32_t is_filled;
    Ptr<Entry> by_id;                                       // sorted
    Ptr<Entry> in_order;                                    // of drawing; the mouse goes the other way
    int32_t count, room;
    Ptr<char> file;                                         // of the background
    Colour colours[4];                                      // of a background without a picture: at the corners, or only the first
    int32_t colour_count;
    int32_t unused_110;                                     // no code touches it
    Ptr<Sprite> border[BorderParts];                        // belong to the menu system
    Ptr<MenuSystem> menu;
    Ptr<Picture> image;                                       // background that fills the screen, or a copy of what lies behind the window
    int32_t unused_keeps_area;                              // the window does not take the size of its tiles
    Point unused_tiles_offset;                              // where they begin then
    NumberList groups;                                      // of Group*
    // A background that is put together from numbered pictures. The code draws one, but the game never makes one.
    struct Tiles {
        uint32_t places, pictures;                          // of memory: x, y and number of each tile; a file name and a sprite for each number
        int32_t changed, is_on, is_being_drawn;
        int32_t place_count, picture_count;
        char file[260];
    } unused_tiles;
    uint32_t unused_draw_after, unused_draw_after_argument; // of original code: called after the window is drawn, and before
    uint32_t unused_draw_before, unused_draw_before_argument;
    uint32_t end_function, end_argument;                    // of original code: called when the window ends
    uint32_t unused_294;                                    // no code touches it
    uint32_t unused_new_ids;                                // a list that would get the id of every new element
    int32_t has_timer, timer_ms, timer_left;                // Note::Timer again and again
    NumberList hotkeys;                                     // of Hotkey*
    int32_t unused_2bc;                                     // only set to 0
    int32_t image_is_copy;                                  // of what lies behind the window
    int32_t unused_2c4;                                     // only set to 0, of a window with a border

    // Creation
    void create_plain(MenuSystem&, Surface&, const Rect& place, uint32_t handler);  // right and bottom of place: the size
    // place without the border
    void create_box(MenuSystem&, Surface&, const Rect& place, uint32_t handler, std::span<const Ptr<Sprite>, BorderParts>, std::span<const Colour, 4>);
    void create_with_sprite(MenuSystem&, Surface&, const char* file, int32_t x, int32_t y, uint32_t handler);
    void create_with_image(MenuSystem&, Surface&, const char* file, uint32_t handler);
    void destroy();

    // Elements. An id that exists already is not checked.
    bool add_button(int32_t id, int32_t x, int32_t y, const char* file, bool has_fourth_picture, bool is_down);
    bool add_text_button(int32_t id, int32_t x, int32_t y, const char* font, const char* text, bool toggles, const char* file);
    bool add_text(int32_t id, int32_t x, int32_t y, const char* font, const char* text);
    bool add_input(int32_t id, int32_t x, int32_t y, const char* font, const char* text, int32_t width);
    bool add_slider(int32_t id, int32_t x, int32_t y, int32_t length, const char* file, int32_t style, bool vertical);
    bool add_sprite(int32_t id, int32_t x, int32_t y, Sprite*, bool owned);
    bool add_picture(int32_t id, int32_t x, int32_t y, const char* file);
    bool add_animation(int32_t id, int32_t x, int32_t y, AnimationSet&);            // belongs to someone else
    bool add_animation(int32_t id, int32_t x, int32_t y, const char* file);
    bool add_film(int32_t id, int32_t x, int32_t y, const char* file, bool doubled);
    Canvas* add_canvas(int32_t id, int32_t x, int32_t y, int32_t width, int32_t height);
    void add(Element*, int32_t id);                         // watched, see Ports: the wide screen moves elements. insert() is what it does
    void insert(Element*, int32_t id);
    int32_t remove(int32_t id);                             // returns the position in the order of drawing; -1: no such element

    int32_t position_of(int32_t id) const;                  // in by_id; -1: none
    Element* find(int32_t id) const;
    Element* find_or_report(int32_t id) const;
    Element* at(int32_t position, int32_t& id) const;       // in the order of drawing
    void put_at(int32_t id, int32_t position);              // in the order of drawing
    uint32_t tell(int32_t id, Kind, Message, int32_t value = 0, uint32_t data = 0); // Kind{}: any kind
    void set_picture(int32_t id, const char* file);

    // What the game's windows say most often
    void set_text(int32_t id, const char* text) { tell(id, Kind::Text, Message::SetText, 0, ports().share_text(text)); }
    void set_text_colour(int32_t id, Colour c) { tell(id, Kind::Text, Message::SetColour, int32_t(c)); }
    void set_text_overflow(int32_t id, int32_t o) { tell(id, Kind::Text, Message::SetVertical, o); }    // as in the layouts
    int32_t lines_of(int32_t id) { return int32_t(tell(id, Kind::Text, Message::GetLines)); }
    int32_t visible_lines_of(int32_t id) { return int32_t(tell(id, Kind::Text, Message::GetHeight)); }
    void set_first_line(int32_t id, int32_t line) { tell(id, Kind::Text, Message::SetFirstLine, line); }
    Canvas* canvas(int32_t id) { return pointer<Canvas>(tell(id, Kind::Canvas, Message::GetContent)); }
    PictureRef* picture(int32_t id) { return pointer<PictureRef>(tell(id, Kind::Picture, Message::GetPicture)); } // null: it is an animation
    void press(int32_t id, bool down) { tell(id, Kind::Button, Message::SetState, down); }
    void press_text_button(int32_t id, bool down) { tell(id, Kind::TextButton, Message::SetState, down); }
    void set_button_text(int32_t id, const char* text) { tell(id, Kind::TextButton, Message::SetText, 0, ports().share_text(text)); }
    void set_input(int32_t id, const char* text) { tell(id, Kind::Input, Message::SetText, 0, ports().share_text(text)); }
    const char* input(int32_t id) { return pointer<const char>(tell(id, Kind::Input, Message::GetText)); }
    void allow_input(int32_t id, int32_t characters) { tell(id, Kind::Input, Message::SetAllowed, characters); }    // Input::Allowed
    void set_range(int32_t id, int32_t first, int32_t last, bool reversed);         // of a slider
    void set_value(int32_t id, int32_t value) { tell(id, Kind::Slider, Message::SetValue, value); }
    int32_t value_of(int32_t id) { return int32_t(tell(id, Kind::Slider, Message::GetValue)); }
    void follow_slider(int32_t id, bool every_step) { tell(id, Kind::Slider, Message::SetFollowing, every_step); }

    // The first three are watched, too. The second name is what they do.
    bool move(int32_t id, int32_t x, int32_t y);
    bool put(int32_t id, int32_t x, int32_t y);
    bool position(int32_t id, int32_t& x, int32_t& y);      // where move() and add_...() would put it
    bool true_position(int32_t id, int32_t& x, int32_t& y) const;
    bool area_of(int32_t id, Rect&);
    bool true_area(int32_t id, Rect&) const;
    bool centre(int32_t id, int32_t y);
    bool size_of(int32_t id, int32_t& width, int32_t& height) const;
    bool lock(int32_t id, bool);
    bool show(int32_t id, bool);
    bool hide_now(int32_t id);                              // and draws the whole window again
    int32_t is_visible(int32_t id) const;
    void set_feels_mouse(int32_t id, int32_t);
    void set_hint(int32_t id, const char* text);
    void clear_hint(int32_t id);
    void set_help(int32_t id, int32_t reports_hover, const char* text);

    // Groups and keys
    int32_t add_group(Group::Kind, std::span<const int32_t> ids);                   // up to a -1; returns the number, or -1 without ids
    bool remove_group(int32_t number);
    void remove_groups();
    void pressed(int32_t id);                               // brings the element's group in order
    void add_hotkey(int32_t id, int32_t key);
    bool press_hotkey(int32_t key);

    // The mouse, in the coordinates of the screen
    bool contains(const Point&) const;
    bool is_on(const Point&, Element*) const;               // and nothing else lies on it there
    bool is_on_for_hint(const Point&, Element*) const;
    Element* element_at(const Point&, bool& on_window) const;
    Element* nearest_slider(const Point&, int32_t& distance) const; // that can be moved with the wheel
    void to_outside(Point& p) const { p.x += inside.left; p.y += inside.top; }
    void to_inside(Point& p) const { p.x -= inside.left; p.y -= inside.top; }

    void draw(Surface&);
    void redraw(const Rect&, bool from_inside);             // this part, later
    Rect changed_area() const;
    void forget_copy();                                     // of what lies behind the window
    void set_shown(int32_t);
    void tick(uint32_t ms);
    void notify(int32_t id, Note, uint32_t value = 0);
private:
    void begin(MenuSystem&, Surface&, uint32_t handler);
    void finish(int32_t x, int32_t y, int32_t width, int32_t height);
    void compose();
    void fill_with_colours();
    void draw_background(Surface&, const Rect&);
    void set_up_group(Group&);
    void set_in_group(Group&, int32_t id);
    template <class E, class... A> E* make(int32_t id, A&&...);
};
static_assert(sizeof(Window) == 0x2c8);
void delete_window(Window*);
} // namespace pc2::sim::gui
