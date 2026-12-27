// The change from one view of the game to another: all windows close and those of the new view open.
#include "sim/building.h"
#include "sim/city.h"
#include "sim/film_screen.h"
#include "sim/game.h"
#include "sim/game_windows.h"
#include "sim/gui_menu.h"
#include "sim/lock.h"
#include "sim/map_view.h"
#include "sim/menu_windows.h"
#include "sim/page_subjects.h"
#include "sim/person.h"
#include "sim/restaurant.h"
#include "sim/sound.h"
#include "sim/timers.h"
#include "sim/view_pages_town.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
// Whole windows without a page. Most of them end the game or come before it.
enum FullView : int32_t { kResults = 9, kResults2, kCurves, kFailedMission, kBriefing = 22, kLoading = 25, kEnd = 29 };
constexpr int32_t kFirstPage = 1;

struct Opened { gui::Window* window; uint32_t number; };
Opened open(Window kind) {
    Opened o;
    o.window = window_ports().open(kind, o.number);
    return o;
}
Opened open_filled(Window kind) {
    const Opened o = open(kind);
    fill_page(kind, *o.window);
    return o;
}
void show(uint32_t number) { window_ports().menu().show(int32_t(number)); }
void forget_subject(Game& g) {
    g.shown_building() = nullptr;
    g.shown_person() = nullptr;
    g.person_was_chosen() = 1;
    g.shown_furniture() = nullptr;
}
void set_first_page(Game& g, int32_t view) {
    g.last_page_number(view) = g.page_number(view);
    g.page_number(view) = kFirstPage;
}

Opened open_town(Game& g) {
    const Opened town = open_filled(Window::TownScreen);
    g.main_window() = town.window;
    return town;
}
void show_town_in(Game& g, gui::Window& w) {
    window_ports().add_map_canvas(w);
    show_town_map(g, *g.played_city().map());
}
Opened open_tabs(Game& g, Window kind) {
    const Opened tabs = open(kind);
    mark_tab(g.view(), *tabs.window);
    g.tabs() = tabs.window;
    return tabs;
}

void change_to_town(Game& g) {
    const Opened town = open_town(g);
    Person* const person = g.shown_person().get();
    Building* const building = person ? nullptr : g.shown_building().get();
    if (const int32_t page = g.page_number(Game::CityView); page == kSubjectPage || page == 3) { // what these are about is not known any more
        set_first_page(g, Game::CityView);
        forget_subject(g);
    }
    show_town_in(g, *town.window);
    const uint32_t page = open_town_page(g, false);
    const Opened tabs = open_tabs(g, Window::TownTabs);
    show(town.number);
    show(page);
    show(tabs.number);
    g.shows_city() = 1;
    if (!g.next_view_option()) return;
    if (building) {
        g.shown_building() = nullptr;
        show_building_page(*building, false);
    } else show_subject(g, nullptr, person, nullptr, true);
}
// These two lie over the town, which stays open.
void change_to_office(Game& g, int32_t view) {
    const bool opens_town = !g.shows_city();
    Opened town{};
    if (opens_town) {
        town = open_town(g);
        show_town_in(g, *town.window);
    }
    uint32_t page;
    if (view == Game::HeadquartersView) {
        g.subject() = kSubjectPage;
        page = open_headquarters_page(g);
    } else {
        page = open_administration_page(g);
        g.subject() = kAdministrationPage;
    }
    const Opened tabs = open_tabs(g, view == Game::HeadquartersView ? Window::HeadquartersTabs : Window::AdministrationTabs);
    if (opens_town) show(town.number);
    show(page);
    show(tabs.number);
    g.shows_city() = 1;
}
void change_to_restaurant(Game& g) {
    Person* const person = g.shown_person().get();
    forget_subject(g);
    const bool is_own = g.shown_restaurant() && g.shown_restaurant()->belongs_to_user();
    const Opened inside = open_filled(is_own ? Window::BranchScreen : Window::RivalScreen);
    g.main_window() = inside.window;
    if (g.page_number(Game::RestaurantView) == kSubjectPage || (!is_own && g.page_number(Game::RestaurantView) == 9)) set_first_page(g, Game::RestaurantView);
    const uint32_t page = is_own ? open_restaurant_page(g) : open_rival_page(g);
    const Opened tabs = open(is_own ? Window::BranchTabs : Window::RivalTabs);
    if (is_own) mark_restaurant_tabs(*tabs.window);
    else mark_rival_tabs(*tabs.window);
    g.tabs() = tabs.window;
    window_ports().add_map_canvas(*inside.window);
    show_inside(g, *g.shown_restaurant());
    show(inside.number);
    show(page);
    show(tabs.number);
    g.shows_city() = 0;
    if (g.next_view_option()) show_subject(g, nullptr, person, nullptr, true);
}
void change_to_pages(Game& g, int32_t view) {
    forget_subject(g);
    Opened main, tabs;
    uint32_t page;
    if (view == Game::PizzaView) {
        main = open_filled(Window::PizzaEditor);
        g.main_window() = main.window;
        page = open_recipe_page(g);
        tabs = open_tabs(g, Window::RecipeTabs);
    } else if (view == Game::StatisticsView) {
        main = open(Window::StatisticsScreen);
        g.main_window() = main.window;
        page = open_statistics_page(g);
        open_statistics_screen(*main.window);
        tabs = open_tabs(g, Window::StatisticsTabs);
    } else {
        main = open_filled(Window::HeadquartersScreen);     // the options have the same window as the headquarters once had
        g.main_window() = main.window;
        page = open_options_page(g);
        tabs = open_tabs(g, Window::OptionTabs);
    }
    show(main.number);
    show(page);
    show(tabs.number);
    g.shows_city() = 0;
}
void close_small_map(Game& g) {
    gui::MenuSystem& menu = window_ports().menu();
    menu.hide(g.small_map_number());
    menu.close(menu.find(g.small_map_number()));
}
void open_alone(Game& g, Window kind) {
    const Opened w = open_filled(kind);
    show(w.number);
    g.main_window() = w.window;
}
void wait_in_failed_mission() {                             // until the user leaves that window
    while (menu_ports().film_plays()) {
        window_ports().menu().run_once(false);
        gui::ports().nap();
        if (gui::ports().is_ending()) return;
    }
}
bool campaign_is_won() {
    constexpr int32_t kLastMission = 9;
    return menu_ports().game_end() == GameEnd::MissionWon && menu_ports().settings().mission > kLastMission;
}
} // namespace

void change_to_next_view(Game& g) {
    int32_t next = g.next_view();
    // It was given up or blown up since the user wanted to see it; the original crashes.
    if ((next == Game::RestaurantView && !g.shown_restaurant()) || (next == Game::HeadquartersView && !has_subject(headquarters_page(g))))
        next = Game::CityView;
    if (!next) {
        g.next_view_option() = 0;
        return;
    }
    if (g.dialog()) close_dialog(g);
    if (g.shows_city() != 1 || (next != Game::HeadquartersView && next != Game::OfficeView)) {
        {
            const Locked timers(g.timers().lock);
            g.shown_map() = nullptr;
            if (g.background()) window_ports().remove(g.background().get());
            g.background() = nullptr;
        }
        close_main_window(g);
    }
    close_tabs(g);
    Person* const person = g.shown_person().get();          // the page forgets him when it closes
    close_page(g);
    g.shown_person() = person;
    g.person_was_chosen() = 1;
    window_ports().menu().drop_input(true, true);
    g.subject() = 0;
    g.view() = next;
    switch (next) {
    case Game::CityView: change_to_town(g); break;
    case Game::HeadquartersView:
    case Game::OfficeView: change_to_office(g, next); break;
    case Game::RestaurantView: change_to_restaurant(g); break;
    case Game::PizzaView:
    case Game::StatisticsView:
    case Game::SystemView: change_to_pages(g, next); break;
    case kResults:
    case kResults2:
    case kCurves:
        if (!g.paused()) g.pause();
        close_small_map(g);
        open_alone(g, next == kCurves ? Window::ResultCurves : Window::ResultPoints);
        break;
    case kFailedMission:
        close_small_map(g);
        open_alone(g, Window::MissionFailed);
        wait_in_failed_mission();
        return;                                             // the program or the game ends: the next view stays wanted
    case kBriefing:
        if (!g.paused()) g.pause();
        close_small_map(g);
        if (campaign_is_won()) {
            window_ports().sound().stop_statement();
            for (const char* const film : {"won_s.bik", "credits_s.bik"}) play_film(0, film);
            menu_ports().next_page() = MenuPage::Main;
            g.goes_on() = 0;
            return;
        }
        open_alone(g, Window::MissionBriefing);
        break;
    case kLoading: open_alone(g, Window::LoadGameScreen); break;
    case kEnd: g.goes_on() = 0; break;
    default: break;
    }
    g.next_view() = 0;
    window_ports().menu().put_to_front(g.small_map_number());
    g.next_view_option() = 0;
}
} // namespace pc2::sim
