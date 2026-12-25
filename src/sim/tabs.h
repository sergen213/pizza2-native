#pragma once
#include <cstdint>
#include "sim/gui_element.h"

namespace pc2::sim {
namespace gui { struct Window; }
// The rows of buttons that choose a page, as functions that are told what happens in their windows. value: not used.
void on_recipe_tabs_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_statistics_tabs_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_option_tabs_event(gui::Window&, int32_t id, gui::Note, uint32_t value);

// The pages themselves, which are not native in this part of the program yet.
class TabPorts {
public:
    enum class Row { Recipes, Statistics, Options };
    virtual gui::MenuSystem& menu() = 0;
    virtual void close_page() = 0;
    virtual void mark_tab(Row, gui::Window& tabs) = 0;              // of the page that is shown
    virtual uint32_t open_page(Row) = 0;                            // returns the number of its window
    virtual void show_tutorial() = 0;                               // its window, in front again
    virtual void next_tutorial_text() = 0;
    // The pizza editor shows an ingredient in the place of the pointer
    virtual bool pointer_is_ingredient() = 0;
    virtual uint8_t& pointer_is_over_tabs() = 0;                    // and has to be the arrow
protected:
    ~TabPorts() = default;
};
void set_tab_ports(TabPorts&);
} // namespace pc2::sim
