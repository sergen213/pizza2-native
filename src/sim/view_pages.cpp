// Which page a view shows, and how the game changes from one view to another.
#include "sim/building.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/game_queries.h"
#include "sim/game_windows.h"
#include "sim/gui_menu.h"
#include "sim/map.h"
#include "sim/person.h"
#include "sim/restaurant.h"
#include "sim/sound.h"
#include "sim/window_events.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
enum View : int32_t { kCity1 = 1, kCity2, kCity3, kRestaurant = 4, kProgram = 9 };
bool shows_city(int32_t view) { return view == kCity1 || view == kCity2 || view == kCity3; }
constexpr int32_t kSelected = 10;                           // page number in both tables: about what was clicked
constexpr int32_t kFirstPage = 1;

uint32_t open_page(Game& g, Window kind) {
    uint32_t number;
    gui::Window* const w = window_ports().open(kind, number);
    window_ports().fill(kind, *w);                          // the last page is still there
    g.page() = w;
    return number;
}
uint32_t open_selected(Game& g) {
    const uint32_t number = window_ports().open_selected(g.selected_page());
    g.page() = window_ports().menu().find(int32_t(number));
    return number;
}
} // namespace

void close_page(Game& g) {
    gui::Window* const w = g.page().get();
    g.page() = nullptr;
    window_ports().menu().close(w);
}
uint32_t open_restaurant_page(Game& g) {
    constexpr Window kPages[] = {Window::BranchInformation, Window::BranchStaff,     Window::BranchFurnishing, Window::BranchMenu,
                                 Window::BranchBalance,     Window::BranchAdvertising, Window::BranchDecorator,  Window::BranchManager};
    constexpr int32_t kExpansion = 9, kHiring = 11;
    g.page_state() = 0;
    if (g.dialog()) close_dialog(g);
    switch (const int32_t page = g.page_number(g.view())) {
    case kExpansion: {
        Restaurant& r = *g.shown_restaurant();
        if (!r.closed()) return open_page(g, Window::BranchExpansion);
        uint32_t number;
        gui::Window* const w = window_ports().open(Window::UnderConstruction, number);
        g.shown_building() = r.building();
        window_ports().fill(Window::UnderConstruction, *w);
        g.page() = w;
        return number;
    }
    case kSelected: return open_selected(g);
    case kHiring: return open_page(g, Window::HireStaff);
    default: return open_page(g, kPages[page - 1]);         // there is no other number
    }
}
uint32_t open_town_page(Game& g, bool marks_tab) {
    constexpr Window kPages[] = {Window::TownInformation, Window::TownCharacters,      Window::ConstructBuilding,  Window::TownAims,
                                 Window::TownBalance,     Window::TownAdvertising, Window::WarehouseDeliveries, Window::WarehouseExpansion};
    constexpr int32_t kDeliveries = 7, kExpansion = 8, kRent = 11;
    g.page_state() = 0;
    if (const int32_t page = g.page_number(g.view()); (page == kDeliveries || page == kExpansion) && !g.shown_building()) { // these are about a warehouse
        g.last_page_number(kCity1) = g.page_number(kCity1); // of this view, whichever is shown
        g.page_number(kCity1) = kFirstPage;
    }
    if (Building* const b = g.shown_building().get()) {
        Sound& sound = window_ports().sound();
        if (b->hours_of_work()) sound.play_building(int32_t(BuildingType::BuildingSite), 0);
        else if (b->type() != BuildingType::Headquarters) sound.play_building(int32_t(b->type()), 0);
        else sound.play_building(int32_t(BuildingType::Headquarters), window_ports().headquarters_level(*g.company_or_none(b->company())));
    }
    if (g.dialog()) close_dialog(g);
    const int32_t page = g.page_number(g.view());
    const uint32_t number = page == kSelected ? open_selected(g) : open_page(g, page == kRent ? Window::RentBuilding : kPages[page - 1]);
    if (marks_tab) window_ports().mark_tab(g.view(), g.tabs().get());
    return number;
}
void change_view(Game& g, int32_t view, int32_t option) {
    if (view == kProgram) {
        gui::MenuSystem& menu = window_ports().menu();
        menu.hide(g.small_map_number());
        menu.close(menu.find(g.small_map_number()));
    }
    g.next_view() = view;
    g.next_view_option() = option;
    if (shows_city(view)) window_ports().sound().enter_city();
    else window_ports().sound().leave_city();
}
void show_person(Game& g, Person& p) {
    g.shown_person() = &p;
    g.person_was_chosen() = 1;
    if (p.inside()) {
        Building& at = *p.building();
        Restaurant* const r = restaurant_of(g, at.company(), at.premises());
        if (!r) return;
        if (g.view() != kRestaurant) {
            g.shown_restaurant() = r;
            window_ports().sound().choose_music();
            change_view(g, kRestaurant, 1);
            return;
        }
    } else if (!shows_city(g.view())) {
        change_view(g, kCity1, 1);
        return;
    }
    window_ports().show_person(p);
}
void show_own_restaurant(Game& g) {
    Company* const c = g.company(g.own_company()).get();
    if (!c || c->restaurants().count <= 0) return;
    if (Restaurant* const shown = g.shown_restaurant().get(); shown && shown->company() == g.own_player_company()) return;
    g.shown_restaurant() = c->restaurants().at<Restaurant>(0);
    window_ports().sound().choose_music();
}
void stop_placing(Game& g, bool tells_page) {
    Restaurant* const r = g.shown_restaurant().get();
    if (!r) return;
    if (gui::Window* const page = g.page().get(); tells_page && page) {
        page->notify(kFurnishingEnds, gui::Note::Answer);
        page->notify(window_ports().furniture_button(), gui::Note::Button);
    }
    Map* const map = r->map().get();
    if (map) window_ports().take_away_placed_furniture(*map);
    g.placed_type() = -1;
    if (map) map->field_60() = 0;
    g.can_be_placed() = 0;
}
} // namespace pc2::sim
