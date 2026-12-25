#pragma once
#include <cstdint>
#include "sim/object.h"

namespace pc2::sim {
namespace gui { struct Image; struct MenuSystem; struct Window; }
enum class Window : uint8_t;

// Boxes over everything else while the game is busy or waits for an answer.
void show_loading_box(bool greys_picture);              // greys_picture: on a grey copy of the picture that the screen shows
void hide_loading_box();
void show_note(const char* button, const char* text);   // returns when the button was pressed

class BoxPorts {
public:
    virtual gui::MenuSystem& menu() = 0;
    virtual gui::Window* open(Window, uint32_t& number) = 0;        // not shown yet
    virtual Ptr<gui::Window>& box() = 0;                            // the one that is open
    virtual int32_t& note_was_read() = 0;                           // set by the box
protected:
    ~BoxPorts() = default;
};
void set_box_ports(BoxPorts&);
gui::Image& grey_copy_of_screen(gui::MenuSystem&);      // on the game's heap (boxes_picture.cpp)
} // namespace pc2::sim
