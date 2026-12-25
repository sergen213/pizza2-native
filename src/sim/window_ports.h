#pragma once
#include <cstdint>
#include "sim/image.h"
#include "sim/window.h"

namespace pc2::sim {
enum class Job : int32_t;
struct Archives;
struct Building;
struct Cell;
struct Company;
struct Furniture;
struct List;
struct Map;
struct Object;
struct Person;
struct Restaurant;
struct Sound;
namespace gui { struct Canvas; struct MenuSystem; struct Window; enum class Note : int32_t; }
// What the code of the windows needs from original code and from the engine.
class WindowPorts {
public:
    virtual gui::MenuSystem& menu() = 0;
    virtual Sound& sound() = 0;
    virtual Archives& archives() = 0;
    virtual gui::Window* open(Window, uint32_t& number) = 0;                // not shown yet
    virtual void remove(Object*) = 0;                                       // ends it as its class wants it, and frees the memory

    // Parts of the windows that are not native yet
    virtual void fill(Window, gui::Window&) = 0;                            // a page that was just opened
    virtual void mark_tab(int32_t view, gui::Window* tabs) = 0;             // of the page that is shown
    virtual void fill_subject(Window, gui::Window&) = 0;                    // a page about what was clicked
    virtual void take_away_placed_furniture(Map&) = 0;                      // the picture that hangs on the mouse

    virtual int32_t furniture_button() = 0;                                 // that is pressed on the page of furniture, or -1
    virtual int32_t& asked_letter() = 0;                                    // the letter that the open question is about, or -1
    virtual uint32_t restaurant_end_function() = 0;                         // leave_restaurant_window(), as gui::Window::end_function wants it
    virtual void show_inside(Restaurant&) = 0;
    virtual uint32_t menu_failure_handler() = 0;                            // of the window without a game
    virtual void follow(Person&) = 0;                                       // with the view
    virtual void visit(Building&, bool) = 0;                                // shows it on the map
    enum class FurnitureTool : int32_t { Move, Sell, Look };
    virtual FurnitureTool furniture_tool() = 0;                             // of the page where furniture is placed
    virtual void move_furniture(Furniture&) = 0;
    virtual void sell_furniture(Furniture&) = 0;
    // What belongs to whole views
    virtual void mark_rival_tabs(gui::Window*) = 0;
    virtual void wait_in_failed_mission() = 0;                              // until the user leaves that window
    virtual bool campaign_is_won() = 0;
    virtual void play_ending() = 0;                                         // of a campaign, and then to the main menu
    // The map in the main window
    virtual Ptr<gui::Window>& map_window() = 0;
    virtual Size screen() = 0;
    virtual void add_map_canvas(gui::Window&) = 0;                          // has a repair for the wide screen, like the two below
    virtual void create_map_view(gui::Canvas*, int32_t height) = 0;         // null: the same canvas as before
    virtual int32_t zoom() = 0;                                             // of that view: its height
    virtual void draw_map(Map&, const Rect& view) = 0;                      // the pictures of high resolution and the wide view have their own ways for these two
    virtual void draw_building_site(Object& picture, gui::Canvas&) = 0;
    virtual Object* load_picture(const char* file) = 0;                     // null: there is none
    virtual void forget_figures() = 0;                                      // the pictures of people that do not fit any more
    virtual void set_view_limits(Map&) = 0;                                 // these two have repairs for the wide screen
    virtual void set_height(int32_t) = 0;
    virtual float& least_daylight() = 0;
    virtual int32_t& light() = 0;
    virtual void draw_small_picture(gui::Canvas&, Object* picture) = 0;     // null: black
    virtual void draw_disc(gui::Canvas&, int32_t x, int32_t y, int32_t radius, uint32_t colour) = 0;
    virtual Point position_of(Person&) = 0;                                 // on the map
    struct AutomaticSaves { int32_t minutes, passed, count, next; };        // minutes: between two, -1: none
    virtual AutomaticSaves& automatic_saves() = 0;
    virtual Size map_view() = 0;                                            // of the shown map, in its own dots
    // Of people; until they are native
    virtual bool is_on_floor(Person&) = 0;                                  // not on a seat
    virtual const Cell* cell_of(Person&) = 0;
    virtual bool would_be_locked_in(Person&, const List& cells) = 0;        // if furniture stood on them
    virtual void hide_in(Person&, Building*) = 0;
    virtual void avoid_obstacles(Person&) = 0;                              // look for another way
    virtual void go_to(Person&, int32_t errand, Building*) = 0;
    virtual void set_job(Person&, Job) = 0;
    virtual void set_bubble(Person&, int32_t) = 0;
    virtual void give_up_job(Person&) = 0;
    virtual void leave_program() = 0;                                       // the main loop ends the game
    virtual void save_options() = 0;
    virtual bool has_saved_game() = 0;
protected:
    ~WindowPorts() = default;
};
void set_window_ports(WindowPorts&);
WindowPorts& window_ports();
} // namespace pc2::sim
