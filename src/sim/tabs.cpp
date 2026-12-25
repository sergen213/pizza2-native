#include "sim/tabs.h"
#include <algorithm>
#include <span>
#include "sim/game.h"
#include "sim/game_windows.h"
#include "sim/gui_menu.h"
#include "sim/gui_window.h"
#include "sim/player.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
TabPorts* g_ports;
struct Tab { int32_t button, page; };
constexpr Tab kRecipeTabs[] = {{1012, 1}, {1022, 2}, {1023, 3}, {1024, 4}, {1025, 5}, {1027, 6}, {1028, 7}, {1029, 8}};
constexpr Tab kStatisticsTabs[] = {{1000, 1}, {1001, 2}, {1002, 3}, {1003, 4}, {1004, 5}, {1005, 6}};
constexpr Tab kOptionTabs[] = {{1009, 1}, {1012, 2}, {1011, 3}, {1008, 4}, {1013, 5}};

const Tab* tab_of(std::span<const Tab> tabs, int32_t button) {
    const auto t = std::ranges::find(tabs, button, &Tab::button);
    return t == tabs.end() ? nullptr : &*t;
}
void choose_page(Game& g, int32_t page) {
    const int32_t view = g.view();
    g.last_page_number(view) = g.page_number(view);
    g.page_number(view) = page;
}
void show_pointer(bool shown) {
    constexpr int32_t kUnchanged = -9999;
    window_ports().menu().show_cursor(shown, kUnchanged, kUnchanged);
}
} // namespace
void set_tab_ports(TabPorts& p) { g_ports = &p; }

void on_recipe_tabs_event(gui::Window&, int32_t id, gui::Note note, uint32_t) {
    using Row = TabPorts::Row;
    constexpr int32_t kMainButton = 1020, kCreateRecipe = 1022;
    constexpr int32_t kTutorialCreatesRecipe = 5;       // the step in which it waits for this page
    switch (note) {
    case gui::Note::Hover:
        g_ports->pointer_is_over_tabs() = 1;
        show_pointer(false);
        break;
    case gui::Note::HoverLeave:
        g_ports->pointer_is_over_tabs() = 0;
        if (g_ports->pointer_is_ingredient()) show_pointer(true);
        break;
    case gui::Note::Button: {
        const Tab* const tab = tab_of(kRecipeTabs, id);
        if (!tab) return;
        Game& g = game();
        if (id == kCreateRecipe)
            if (Player::Tasks& t = *g.player(0)->tasks(); !t.is_over() && t.tutorial_step() == kTutorialCreatesRecipe) {
                ++t.tutorial_step();
                show_tutorial(g, false);
            }
        g.main_window()->tell(kMainButton, gui::Kind::Button, gui::Message::SetState, 1);
        choose_page(g, tab->page);
        close_page(g);
        g_ports->mark_tab(Row::Recipes, *g.tabs());
        window_ports().menu().show(int32_t(g_ports->open_page(Row::Recipes)));
        break;
    }
    default: break;
    }
}
void on_statistics_tabs_event(gui::Window&, int32_t id, gui::Note note, uint32_t) {
    using Row = TabPorts::Row;
    if (note != gui::Note::Button) return;
    Game& g = game();
    if (const Tab* const tab = tab_of(kStatisticsTabs, id)) choose_page(g, tab->page);
    g_ports->mark_tab(Row::Statistics, *g.tabs());      // the button for the manager, too, opens the page again that is there already
    close_page(g);
    const uint32_t page = g_ports->open_page(Row::Statistics);
    g_ports->show_tutorial();
    window_ports().menu().show(int32_t(page));
}
void on_option_tabs_event(gui::Window&, int32_t id, gui::Note note, uint32_t) {
    using Row = TabPorts::Row;
    if (note != gui::Note::Button) return;
    const Tab* const tab = tab_of(kOptionTabs, id);
    if (!tab) return;
    Game& g = game();
    choose_page(g, tab->page);
    g_ports->mark_tab(Row::Options, *g.tabs());
    close_page(g);
    window_ports().menu().show(int32_t(g_ports->open_page(Row::Options)));
}
} // namespace pc2::sim
