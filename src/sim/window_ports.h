#pragma once
#include <cstdint>
#include "sim/image.h"
#include "sim/window.h"

namespace pc2::sim {
struct Archives;
struct Map;
struct Object;
struct Sound;
namespace gui { struct Canvas; struct MenuSystem; struct Window; }
// What the code of the windows needs from the program and from the engine.
class WindowPorts {
public:
    virtual gui::MenuSystem& menu() = 0;
    virtual Sound& sound() = 0;
    virtual Archives& archives() = 0;
    virtual gui::Window* open(Window, uint32_t& number) = 0;                // not shown yet
    virtual bool kind_of(const gui::Window&, Window& kind) = 0;             // false: not one of ours
    virtual void remove(Object*) = 0;                                       // ends it as its class wants it, and frees the memory

    virtual int32_t furniture_button() = 0;                                 // that is pressed on the page of furniture, or -1
    virtual int32_t& asked_letter() = 0;                                    // the letter that the open question is about, or -1
    virtual uint32_t restaurant_end_function() = 0;                         // leave_restaurant_window(), as gui::Window::end_function wants it
    virtual uint32_t menu_failure_handler() = 0;                            // of the window without a game
    enum class FurnitureTool : int32_t { Move, Sell, Look };
    virtual FurnitureTool furniture_tool() = 0;                             // of the page where furniture is placed
    // The map in the main window
    virtual Ptr<gui::Window>& map_window() = 0;
    virtual Size screen() = 0;
    virtual void create_map_view(gui::Canvas*, int32_t height) = 0;         // null: the same canvas as before
    virtual int32_t zoom() = 0;                                             // of that view: its height
    virtual Size map_view() = 0;                                            // of the shown map, in its own dots
    virtual float& least_daylight() = 0;
    virtual int32_t& light() = 0;
    // Functions that the wide screen and the pictures of high resolution watch or replace, so they are always called this way
    virtual void add_map_canvas(gui::Window&) = 0;                          // these four: map_view.h
    virtual void set_height(int32_t) = 0;
    virtual int32_t greatest_height() = 0;
    virtual void set_view_limits(Map&) = 0;                                 // Map::find_view_limits()
    virtual void draw_map(Map&, const Rect& view) = 0;                      // Map::draw()
    virtual void draw_building_site(Object& picture, gui::Canvas&) = 0;
    virtual void draw_disc(gui::Canvas&, int32_t x, int32_t y, int32_t radius, uint32_t colour) = 0;    // Surface::draw_disc()

    struct AutomaticSaves { int32_t minutes, passed, count, next; };        // minutes: between two, -1: none
    virtual AutomaticSaves& automatic_saves() = 0;
    virtual void leave_program() = 0;                                       // the main loop ends the game
protected:
    ~WindowPorts() = default;
};
void set_window_ports(WindowPorts&);
WindowPorts& window_ports();

// view_fill.cpp
void fill_page(Window, gui::Window&);                       // puts the present state of the game into a window that was just opened
void mark_tab(int32_t view, gui::Window& tabs);             // presses the tab of the page that this view shows
} // namespace pc2::sim
