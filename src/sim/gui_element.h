#pragma once
#include "sim/changed_area.h"
#include "sim/gui_ports.h"
#include "sim/sprite.h"

namespace pc2::sim::gui {
enum class Kind : int32_t { Button = 1, TextButton, Text, Input, Slider, Picture, Canvas };

// What an element can be told or asked. value is a number, data a pointer or a number; both depend on the message. An element answers 0
// to what it does not understand.
enum class Message : int32_t {
    SetState = 0, SetExactState, IsPressed, SetMode,        // buttons; the states are in gui_press.h
    // The mouse; data: Point* in the window system's picture. The answer tells whether the element holds the mouse from now on.
    MouseMove, MouseLeave, LeftPress, LeftRelease, RightPress, RightRelease,
    Cancel,                                                 // back to what it was before
    Activate,                                               // the keyboard moves on to this element
    GetColour, SetColour, SetText /* data: const char* */, GetText,
    GetLines, GetHeight, GetFirstLine, SetFirstLine, GetStyle, // of a text; GetStyle: Text::Style*
    SetActiveColour, GetActiveColour, SetHoverColour, GetHoverColour, SetCursorColour, GetCursorColour,
    SetColours,                                             // of a slider; data: Colour[3]
    SetFollowing,                                           // a slider reports every step, not only the last
    SetAllowed, GetAllowed,                                 // characters of an input field
    SetVertical,                                            // where a text stands in its height
    Key,
    SetFirst, GetFirst, SetLast, GetLast,                   // values at the ends of a slider
    SetValue, GetValue,                                     // data: which thumb, 0 or 1
    AttachText,                                             // value: number of a text element that shows the slider's value, data: format
    SetReversed, IsReversed, SetThumbs, SetWhole,
    SetLowest, SetHighest,                                  // limits that are narrower than the ends
    GetSliderStyle, Step, GetStep, SetStep,
    GetThumbPosition,                                       // data: Point*
    GetFont, Locked, Unlocked,
    GetContent,                                             // what an element shows: a sprite, an animation (data: where its number goes)...
    SetPicture,                                             // data: PictureRef*; value: the element owns it
    GetPicture, SetTurn, GetTurn,
    Click,                                                  // by a hot key
    Repeat,                                                 // while a button is held
    FilmSummary = 61 /* figures for the authors; never asked for */, StartFilm, StopFilm, PauseFilm, ContinueFilm,
    GetPictures,
    // For the authors' window editor: which properties are there, and what are they?
    HasFont = 200, FontOf, HasText, TextOf, HasColour, ColourOf, HasActiveColour, ActiveColourOf, HasHoverColour, HoverColourOf,
    HasCursorColour, CursorColourOf, HasWidth, WidthOf, HasAlign, AlignOf,
    SetFormat,                                              // data: Format*
    HasVertical, VerticalOf, HasTextOffset, TextOffsetOf, SetTextOffset, HasHeight, HeightOf,
    StartAnimation = 300, StopAnimation
};

// What a window's handler is told. The names are the authors' own (MM_BUTTON and so on).
enum class Note : int32_t {
    AnimationStopped, Button, Edit, EditCancel, EndRightClick, Graphic, GraphicLeftPress, GraphicLeftRelease, GraphicMove,
    GraphicRightPress, GraphicRightRelease, Hotkey, Hover, HoverLeave, Key, LeftButtonDown, LeftButtonUp, LeftClick, MouseMove,
    MovieStopped, RightButtonDown, RightButtonUp, RightClick, Shutdown, Slider, SliderChanged, SliderStart, Static,
    StaticRightClick, Timer, WindowHide, WindowShow, WindowUpdate, LastNormalMessage, User,
    Answer                                                  // between the game's own windows; the id says which: see window_events.h
};

struct Format {
    int16_t width, height;
    int16_t unused_04;                                      // callers give one, nobody reads it
    int16_t text_offset;                                    // of a button's text; kKeepOffset or less: as it is
    int32_t align;
    int32_t vertical;
    static constexpr int16_t kKeepOffset = -100;
};
static_assert(sizeof(Format) == 16);

// A picture from the menu system's store. Everything with the same name shares one sprite.
struct PictureRef {
    char name[64];                                          // capital letters, without directory
    Ptr<Sprite> sprite;
};
static_assert(sizeof(PictureRef) == 0x44);

constexpr int32_t kNoWhere = -999;                          // as left: a rectangle that is empty or unknown

// Something in a window: a button, a text... Original code still calls the functions through the table of its class.
struct Element {
    uint32_t vtable;
    int32_t id;
    Ptr<Window> window;
    Ptr<char> hint;                                         // shown when the mouse rests on the element
    Ptr<char> help;                                         // passed to the window's handler with Note::Hover
    int32_t feels_mouse;
    int32_t grabs_mouse;                                    // everywhere, while a slider is moved
    int32_t locked;
    int32_t visible;
    int32_t reports_hover;
    Rect area;                                              // in the window
    int32_t x, y;                                           // area may begin elsewhere, because of the position in a sprite
    Kind kind;
    uint32_t timer_function;                                // of original code: (element, ms, argument)
    uint32_t timer_argument;
    int32_t ticking;                                        // is in the menu system's list
    int32_t hovered;

    // What every kind does in its own way
    void draw(Surface&, int32_t dx, int32_t dy);
    uint32_t message(Message, int32_t value = 0, uint32_t data = 0);
    bool hit(int32_t dx, int32_t dy);                       // relative to x and y; only asked within the area
    bool hit_for_hint(int32_t dx, int32_t dy);
    void tick(uint32_t ms);
    void destroy();                                         // the memory stays

    void create(int32_t id, int32_t x, int32_t y, Window&, Kind);
    void destroy_base();
    void set_size(int32_t width, int32_t height);
    bool contains(int32_t px, int32_t py);                  // a place in the window
    bool contains_for_hint(int32_t px, int32_t py);
    void move(int32_t x, int32_t y);
    void lock();
    void unlock();
    void show();
    void hide();
    void set_hint(const char* text);
    void clear_hint();
    void set_help(int32_t reports_hover, const char* text); // text may be null
    void start_timer(uint32_t function, uint32_t argument);
    void stop_timer();
    void redraw();
    void notify(Note, uint32_t data = 0);
    void play_sound(uint32_t moment);                       // 0: press, 1: release, 2: take hold of a slider
    MenuSystem& menu();
};
static_assert(sizeof(Element) == 0x54);

void delete_element(Element*);                              // nullptr is allowed
char* copy_text(const char*);
template <class T> T* pointer(uint32_t data) { return from_address<T>(data); }

// "NAME_12" -> "NAME" and 12: pictures that belong together are numbered from there. Without a number they begin with 0.
struct PictureSeries {
    char name[260];
    int32_t next;
    enum class Digits { Any, Two };                         // Two: an ending without two digits belongs to the name
    explicit PictureSeries(const char* file, Digits = Digits::Any);
    void load(MenuSystem&, PictureRef&, bool required = true); // the next one
    void load(MenuSystem&, PictureRef&, int32_t number, bool required) const;
};
} // namespace pc2::sim::gui
