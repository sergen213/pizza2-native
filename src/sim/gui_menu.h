#pragma once
#include <span>
#include "sim/gui_element.h"
#include "sim/gui_list.h"
#include "sim/lock.h"

namespace pc2::sim::gui {
struct Cursor;
struct Tooltip;
struct Popup;
// What the system tells the game: a message number of Windows with its two numbers.
struct InputMessage {
    static constexpr int32_t kNothing = 0, kKeyDown = 0x100, kCharacter = 0x102, kSystemKeyDown = 0x104, kMouseMove = 0x200, kLeftDown = 0x201, kLeftUp = 0x202,
                             kRightDown = 0x204, kRightUp = 0x205, kWheel = 0x20a, kRemoveElement = 500, // the last one is the window system's own
                             kDestroy = 2, kClose = 0x10, kFocus = 0x1c;                         // these never wait: see MenuSystem::receive()
    int32_t message;
    uint32_t first, second;
};
// A call of a window's handler that is waiting.
struct Event {
    uint32_t handler, window;
    int32_t id;
    Note note;
    uint32_t value;
};

struct MenuSystem {
    static constexpr int32_t kWindows = 100, kQueue = 1024;
    struct FontEntry {
        char name[260];
        Ptr<Font> font;
        int32_t users;
        Ptr<FontEntry> next;
    };
    static_assert(sizeof(FontEntry) == 0x110);
    struct PictureEntry { PictureRef picture; int32_t users; };
    static_assert(sizeof(PictureEntry) == 0x48);

    uint32_t vtable;
    int32_t unused_004;                                     // no code touches it
    int32_t clears_screen;                                  // before every picture, for the authors
    Ptr<Surface> context;                                   // of the screen
    Ptr<Archives> archives;
    Ptr<Window> windows[kWindows];                          // from the back to the front
    Rect changed;                                           // on the screen; left = kNoWhere: nothing
    int32_t is_full_screen;
    int32_t draws_at_once;
    Ptr<Picture> screen_image;
    uint32_t screen_surface;
    Ptr<Picture> background;                                // behind all windows
    Ptr<Lock> lock;                                         // of all windows and pictures
    Lock queue_lock;
    Ptr<Window> mouse_window;                               // the one of mouse_element
    Ptr<Window> modal;                                      // the only one that gets input
    Ptr<Element> mouse_element;                             // holds the mouse
    Ptr<Element> keyboard;                                  // gets the keys first
    int32_t draws_all;
    int32_t changed_all;
    int32_t count;
    Ptr<Popup> popup;
    Ptr<Tooltip> tooltip;
    int32_t mouse_x, mouse_y;
    Ptr<Sprite> box_border[8];
    int32_t width, height;                                  // of the screen
    int32_t box_is_open, box_answer, box_is_answered;       // the message box
    int32_t is_active;
    struct BoxStyle {
        Ptr<const char> font;
        Colour button_colour, button_hover_colour, button_active_colour, text_colour;
        Colour background[4];
        Ptr<const char> cancel, ok;
    } box;
    InputMessage input[kQueue];
    Shared<int32_t> input_first, input_end;             // the thread of the window writes the end, the game the beginning
    Event events[kQueue];
    Shared<int32_t> event_first, event_end;             // every thread may write the end, under queue_lock
    Ptr<FontEntry> fonts;
    Ptr<Window> hover_window;                               // the one of hover_element
    int32_t unused_82cc;                                    // this and unused_82d8 are only set to 0
    Ptr<Window> hint_window;                                // the one of hint_element
    Ptr<Element> hover_element;                             // under the mouse
    int32_t unused_82d8;
    Ptr<Element> hint_element;                              // the mouse rests here
    uint32_t hint_time;                                     // when its hint is shown
    int32_t hint_x, hint_y;                                 // from the mouse
    int32_t has_hints;
    int32_t hint_was_shown;
    int32_t hint_delay;
    Ptr<PictureEntry> pictures;                             // sorted by name
    int32_t picture_count, picture_room;
    uint32_t handler;                                       // of the game, for messages that no window wants
    uint32_t sound_function;                                // of original code: (window, id, kind, moment)
    uint32_t thread;                                        // the one that does all the work
    Ptr<Cursor> cursor;
    Ptr<Sprite> cursor_sprite;
    int32_t unused_8318;                                    // only set to 0
    int32_t tells_moves;                                    // the game wants every move of the mouse
    uint32_t system_window;
    NumberList ticking;                                     // of Element*
    Ptr<Window> repeat_window;
    Ptr<Element> repeat_element;                            // gets Message::Repeat
    int32_t repeat_delay, repeat_period, repeat_left;       // ms
    int32_t right_is_down, left_is_down;
    uint32_t cursor_event;
    int32_t has_image;                                      // the screen is an image in memory
    // A cursor that every picture would have in it. The game never loads one. The memory of its name, which nobody writes, is also given as place of the
    // mouse to an element whose window is hidden.
    PictureRef unused_cursor;
    Point unused_cursor_place;
    int32_t unused_cursor_is_shown;
    uint32_t unused_transition;                             // an object that would blend from one picture of the screen to the next; never made
    int64_t counts_per_second;
    int32_t windows_changed;
    int32_t cursor_was_erased;
    Rect cursor_area;                                       // where it was
    Rect drawn;                                             // changed part of the last picture
    int32_t next_number;                                    // of a window
    int32_t draws_all_always;                               // every window for every picture; the game leaves it off

    // Beginning and end: gui_screen.cpp
    void create(Surface& display, uint32_t system_window, Archives&, Size screen);
    void destroy();

    // The screen: gui_screen.cpp
    bool begin_picture();                                   // the context draws on it from now on; false: not now
    void present();                                         // draws everything that is new and shows it
    void move_cursor(Point mouse);                          // without waiting for the next picture
    void set_active(bool);                                  // draws nothing while it is not
    void show_pointer(bool);                                // the arrow of the system

    // Windows. A window's number never comes again.
    uint32_t open(const Rect& place, uint32_t handler);     // without background
    uint32_t open_box(const Rect& place, uint32_t handler);
    uint32_t open(int32_t x, int32_t y, const char* sprite_file, uint32_t handler);
    uint32_t open(const char* image_file, uint32_t handler);
    Window* find(int32_t number, int32_t* position = nullptr) const;
    void close(Window*);
    bool has(const Window*) const;                          // compares only the address, so the window may be deleted
    void show(int32_t number);
    void hide(int32_t number);
    void put_to_back(int32_t number);
    void put_to_front(int32_t number);
    void forget_window(Window*);                            // nothing points to it any more
    void forget_element(Element*);
    void set_background(Picture*);                          // it belongs to the menu system from now on
    void drop_background();
    bool load_box_border(const char* name);
    int32_t ask(const char* text, std::span<const char* const> buttons); // a message box; returns the number of the button, -1: it is open already
    static void answer_box(Window&, int32_t id, Note);

    // Pictures and fonts that several elements share
    bool load_picture(const char* file, bool required, PictureRef&);
    void release_picture(const char* name);
    const PictureEntry* find_picture(const char* name) const;
    void drop_unused_pictures();
    Font* load_font(const char* file);                      // null: no such file
    void release_font(Font*);
    void drop_fonts();

    // Input
    void receive(const InputMessage&);                      // from the system's window (gui_screen.cpp)
    void add_input(const InputMessage&);        // for run_once()
    void process(const InputMessage&);
    void press_key(int32_t key);
    void turn_wheel(uint32_t first, uint32_t second);
    void mouse(int32_t message, int32_t x, int32_t y, uint32_t keys);
    void mouse_is_here();                                   // looks again what lies under it
    void set_mouse(int32_t x, int32_t y, bool drops_moves, bool tells);
    void drop_input(bool keys, bool mouse);                 // that is waiting
    void give_keyboard(Window&, int32_t id);
    void take_keyboard(Element&);
    void drop_keyboard(Element& e) { if (keyboard.get() == &e) keyboard = {}; }
    void start_repeating(Window&, Element&);
    void stop_repeating();
    void play_sound(Window& w, int32_t id, Kind, uint32_t moment);

    // Messages to handlers
    void post(uint32_t handler, uint32_t window, int32_t id, Note, uint32_t value);
    bool tell_game(Note, uint32_t value);
    void deliver();
    void drop_events_of(const Window*);
    void drop_events();

    // Pictures on the screen
    void changed_part(const Rect&);
    void changed_whole();
    void show_hint(const char* text, int32_t x = kNoWhere, int32_t y = kNoWhere); // kNoWhere: beside the mouse
    void hide_hint();
    void draw(Surface&);
    void draw_if_changed();
    int32_t run_once(bool measures);                        // one input message, all events, one picture; returns the ms that it took, or 0
    void tick();
    Sprite* load_cursor(const char* file);                  // null: no such file
    void show_cursor(bool, int32_t dx, int32_t dy);
    void drop_cursor();
    void take_screen(Picture&);
private:
    static inline uint32_t g_last_tick = 0;
    static inline bool g_has_ticked = false;
    int32_t new_place(int32_t& number);
    template <class Create> uint32_t open_window(Create);
    bool picture_position(const char* name, int32_t& position) const; // where it is, or belongs
    void end_hint();                                        // tells the window that the mouse is gone
    void end_hover();
    bool give_to_holder(Message);
    bool give_to_window(Message, Window&, uint32_t& held);
};
static_assert(sizeof(MenuSystem) == 0x83e8);
} // namespace pc2::sim::gui
