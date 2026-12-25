#pragma once
#include <cstdint>
#include "sim/window.h"

namespace pc2::sim {
struct Archives;
struct Company;
struct Map;
struct Object;
struct Person;
struct Sound;
namespace gui { struct MenuSystem; struct Window; }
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
    virtual uint32_t open_selected(int32_t what) = 0;                       // the page about what was clicked; returns its number
    virtual void show_person(Person&) = 0;                                  // the page about somebody
    virtual void take_away_placed_furniture(Map&) = 0;                      // the picture that hangs on the mouse

    virtual int32_t furniture_button() = 0;                                 // that is pressed on the page of furniture, or -1
    virtual int32_t colour_number(Company&) = 0;                            // 0 to 6; 7: none of them
    virtual int32_t headquarters_level(Company&) = 0;
    virtual int32_t& asked_letter() = 0;                                    // the letter that the open question is about, or -1
    virtual void leave_program() = 0;                                       // the main loop ends the game
    virtual void save_options() = 0;
protected:
    ~WindowPorts() = default;
};
void set_window_ports(WindowPorts&);
WindowPorts& window_ports();
} // namespace pc2::sim
