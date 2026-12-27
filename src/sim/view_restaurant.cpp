// The window with the inside of a restaurant of the user: its bar with the name and the arrows, the clicks on the floor, and the page about
// extending it.
#include <cstdio>
#include "sim/building.h"
#include "sim/city.h"
#include "sim/clock.h"
#include "sim/company.h"
#include "sim/furniture.h"
#include "sim/game.h"
#include "sim/game_queries.h"
#include "sim/game_windows.h"
#include "sim/goals.h"
#include "sim/gui_menu.h"
#include "sim/map_picture.h"
#include "sim/map_view.h"
#include "sim/menu_windows.h"
#include "sim/messages.h"
#include "sim/missions.h"
#include "sim/new_list.h"
#include "sim/number_display.h"
#include "sim/object_windows.h"
#include "sim/person.h"
#include "sim/player.h"
#include "sim/restaurant.h"
#include "sim/rounding.h"
#include "sim/sound.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"
#include "sim/view_pages_town.h"
#include "sim/window_events.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
enum Page : int32_t { kInformationPage = 1, kStaffPage = 2, kManagerPage = 8, kExtensionPage = 9, kHiringPage = 11 };
enum Id : int32_t {
    kBefore = 1013, kNext, kToTown = 1018, kToRestaurants, kToRecipes, kToStatistics, kToOptions, kName = 1039, kChoose = 1036, kFloor = 45,
    kMoney = 1072, kLogo = 8008
};
constexpr int32_t kUpKey = 305, kDownKey = 307;
constexpr int32_t kFirstLetter = 7000, kLastLetter = 7010;
constexpr int32_t kNoGroup = -1;

Company* g_company;                                         // whose restaurants the arrows go through
int32_t g_number;                                           // of the shown one
int32_t g_group = kNoGroup;                                 // of the buttons for other views

int32_t page(Game& g) { return g.page_number(g.view()); }
void set_page(Game& g, int32_t view, int32_t number) {
    g.last_page_number(view) = g.page_number(view);
    g.page_number(view) = number;
}
void forget_person(Game& g) {
    g.shown_person() = nullptr;
    g.person_was_chosen() = 1;
}
void show_page(Game& g) { window_ports().menu().show(int32_t(open_restaurant_page(g))); }
void mark_tabs(Game& g) { mark_restaurant_tabs(*g.tabs()); }

// Changes to the restaurant with the number g_number.
void change_restaurant(Game& g, gui::Window& w, bool tells_page) {
    Restaurant& r = *g_company->restaurants().at<Restaurant>(g_number);
    g.shown_restaurant() = &r;
    Sound& sound = window_ports().sound();
    sound.choose_music();
    sound.change_restaurant(&r);
    g_number = r.number();
    w.set_text(kName, r.name());
    show_inside(g, r);
    show_stars(w);
    // What a page is about belongs to the last restaurant. The original opens the page of a rival here, not of the user's restaurant; its
    // number is the first one in both.
    const auto show_first_page = [&g] {
        g.subject() = 0;
        close_page(g);
        set_page(g, Game::RestaurantView, kInformationPage);
        window_ports().menu().show(int32_t(open_rival_page(g)));
    };
    if (g.shown_person()) {
        forget_person(g);
        show_first_page();
    }
    if (g.shown_furniture()) {
        g.shown_furniture() = nullptr;
        show_first_page();
    }
    const bool can_stay = !r.closed() || page(g) == kExtensionPage;
    if (!can_stay || (!r.count_staff(1) && page(g) == kManagerPage)) w.notify(kShowFirstPage, gui::Note::Answer);
    else mark_tabs(g);
    if (tells_page) g.page()->notify(kOtherRestaurant, gui::Note::Answer, uint32_t(r.number()));
}
// The page about somebody ends because another restaurant was chosen.
void leave_person(Game& g) {
    constexpr int32_t kInformationTab = 1012, kSubjectTab = 1021;
    gui::Window& tabs = *g.tabs();
    forget_person(g);
    set_page(g, Game::RestaurantView, kInformationPage);
    close_page(g);
    open_restaurant_page(g);                                // it is not shown: the original forgot that
    tabs.press(kInformationTab, true);
    tabs.lock(kInformationTab, true);
    tabs.press(kSubjectTab, false);
    tabs.lock(kSubjectTab, false);
    tabs.show(kSubjectTab, false);
}
void choose_restaurant(Game& g, gui::Window& w) {
    const List& all = g_company->restaurants();
    if (all.count <= 0) return;
    List* const lines = new_list();
    for (int32_t i = 0, n = all.count; i < n; ++i) {
        auto& r = *all.at<Restaurant>(i);
        if (page(g) == kExtensionPage && r.size() >= 2) continue;       // cannot become larger
        auto* const line = static_cast<ListEntry*>(host().allocate(sizeof(ListEntry)));
        line->create(r.name(), uint32_t(r.number()), 0);
        lines->add(line);
    }
    // else the list stays in memory
    if (lines->count) choose_from_list(g, kRestaurantWasChosen, texts()[text_id::kChooseRestaurant], texts()[text_id::kSpace], lines, 0, &w);
}

void on_button(Game& g, gui::Window& w, int32_t id) {
    const auto change_to = [&g](int32_t view) {
        g.person_was_chosen() = 0;
        g.shown_person() = nullptr;
        change_view(g, view, 0);
    };
    if (g.dialog()) close_dialog(g);
    switch (id) {
    case kBefore:
    case kNext:
        if (g_company->restaurants().count <= 0) break;
        g_number = (id == kBefore ? restaurant_before : restaurant_after)(g, g_number, page(g) != kExtensionPage);
        change_restaurant(g, w, true);
        break;
    case kChoose: choose_restaurant(g, w); break;
    case kToTown: change_to(Game::CityView); break;
    case kToRecipes: change_to(Game::PizzaView); break;
    case kToStatistics: change_to(Game::StatisticsView); break;
    case kToOptions: change_to(Game::SystemView); break;
    default: break;
    }
}
void on_floor_clicked(Game& g, const int32_t* mouse) {
    if (g.placed_type() != -1 || !g.shown_restaurant()) return; // the last one was given up; the original crashes
    const Hit& hit = *g.shown_restaurant()->pick(mouse[0], mouse[1]);
    if (hit.kind == Hit::PersonHit && hit.what) {
        auto& p = *static_cast<Person*>(hit.what.get());
        if (p.condition() == Condition::Abducted) show_message(g, kHelpWasRead, texts()[text_id::kAttention], texts()[text_id::kPersonWasKidnapped], nullptr);
        else show_subject(g, nullptr, &p, nullptr, false);
    } else if (hit.kind == Hit::FurnitureHit) {
        using Tool = WindowPorts::FurnitureTool;
        auto& f = *static_cast<Furniture*>(hit.what.get());
        const Tool tool = window_ports().furniture_tool();
        const bool always_looks = f.kind() == int32_t(FurnitureKind::IngredientBox) || (f.kind() == int32_t(FurnitureKind::Oven) && tool == Tool::Look);
        if (always_looks || g.page_state() != kHiringPage || tool == Tool::Look) show_subject(g, nullptr, nullptr, &f, false);
        else if (tool == Tool::Move) take_up_furniture(f);
        else if (tool == Tool::Sell) sell_shown_furniture(f);
    }
}
void on_answer(Game& g, gui::Window& w, int32_t id, uint32_t value) {
    if (!g.shown_restaurant()) return;
    const auto show_other_page = [&g](int32_t number) {
        g.shown_furniture() = nullptr;
        forget_person(g);
        set_page(g, Game::RestaurantView, number);
        mark_tabs(g);
        close_page(g);
        show_page(g);
    };
    switch (id) {
    case kRestaurantIsGone: change_view(g, g.company(g.own_company())->restaurants().count < 1 ? Game::CityView : Game::RestaurantView, 0); break;
    case kShowFirstPage:
    case kShowFirstPage2:
    case kShowFirstPage3:
        g.shown_furniture() = nullptr;
        forget_person(g);
        if (g.view() == Game::RestaurantView) show_other_page(kInformationPage);
        break;
    case kStaffHasChanged:
        if (page(g) != kManagerPage) {
            if (g.view() == Game::RestaurantView) mark_tabs(g);
        } else if (!g.shown_restaurant()->count_staff(1)) show_other_page(kInformationPage);
        break;
    case kNameHasChanged: w.set_text(kName, g.shown_restaurant()->name()); break;
    case kRestaurantWasChosen:
        if (auto* const r = g_company->restaurants().at<Restaurant>(g.dialog_value())) {
            g_number = r->number();
            change_restaurant(g, w, true);
            if (g.shown_person()) leave_person(g);
        }
        break;
    case kRecipeChosen:
        set_page(g, Game::PizzaView, 1);
        g.shown_recipe() = gui::pointer<Recipe>(value);
        change_view(g, Game::PizzaView, 0);
        break;
    case kShowBuilding:
    case kShowBuilding2:
        g.shown_building() = gui::pointer<Building>(value);
        g.shown_building()->show();
        change_view(g, Game::CityView, 1);
        break;
    case kPersonIsGone:
        close_page(g);
        set_page(g, Game::RestaurantView, kInformationPage);
        show_page(g);
        break;
    case kVisitBuilding:
        forget_person(g);
        show_building_page(*gui::pointer<Building>(value), true);
        break;
    case kRestaurantHasChanged: mark_tabs(g); break;
    case kStarsHaveChanged: show_stars(w); break;
    case kExtensionBegins: show_other_page(kExtensionPage); break;
    default: break;
    }
}
} // namespace

void leave_restaurant_window() {
    Game& g = game();
    window_ports().sound().leave_restaurant();
    g.money_display()->close();
    g_group = kNoGroup;
    if (page(g) == kHiringPage) set_page(g, Game::RestaurantView, kStaffPage);
}
void fill_restaurant_window(gui::Window& w) {
    Game& g = game();
    constexpr int32_t kFirstDecoration = 1041, kDecorations = 5;
    for (int32_t i = 0; i < kDecorations; ++i) w.set_feels_mouse(kFirstDecoration + i, false);
    Restaurant* const r = g.shown_restaurant().get();
    window_ports().sound().enter_restaurant(r);
    w.end_function = window_ports().restaurant_end_function();
    w.end_argument = 0;
    w.add_hotkey(kBefore, kUpKey);
    w.add_hotkey(kNext, kDownKey);
    Company& own = *g.company(g.own_company());
    g_company = &own;
    if (g_group != kNoGroup) w.remove_group(g_group);
    if (g.restaurants_in(g.current_city(), -1)) {
        constexpr int32_t kViews[] = {kToRestaurants, kToTown, kToRecipes, kToStatistics, kToOptions};
        g_group = w.add_group(gui::Group::Kind::OneDown, kViews);
        if (!g.shown_restaurant() && own.restaurants().count) {
            g.shown_restaurant() = own.restaurants().at<Restaurant>(0);
            window_ports().sound().choose_music();
        }
    } else {
        constexpr int32_t kViews[] = {kToTown, kToRecipes, kToStatistics, kToOptions};
        g_group = w.add_group(gui::Group::Kind::OneDown, kViews);
        w.press(kToRestaurants, false);
        w.show(kToRestaurants, false);
    }
    g_number = r->number();
    show_time(g, &w);
    show_logo(w, kLogo, &own);
    w.set_text(kName, r->name());
    g.money_display()->open(address_of(&w), kMoney);
    g.money_display()->set(int64_t(own.money()), false);
    show_stars(w);
    if (!g.player(0)->tasks()->is_over()) show_tutorial(g, true);
}
void on_restaurant_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    Game& g = game();
    if (id >= kFirstLetter && id <= kLastLetter) {
        open_letter(g, int32_t(note), id);
        return;
    }
    switch (note) {
    case gui::Note::Button:
        on_button(g, w, id);
        on_answer(g, w, id, value);
        break;
    case gui::Note::GraphicLeftPress:
        if (id != kFloor) on_floor_clicked(g, gui::pointer<int32_t>(value));
        break;
    case gui::Note::GraphicLeftRelease:
    case gui::Note::GraphicMove:
    case gui::Note::GraphicRightPress:
    case gui::Note::GraphicRightRelease: drag_map(g, id, note, *gui::pointer<MouseMove>(value)); break;
    case gui::Note::WindowHide:
        g.messages().hide(false);
        close_tutorial(g);
        break;
    case gui::Note::WindowShow: g.messages().show(address_of(&w), kFirstLetter); break;
    case gui::Note::Answer: on_answer(g, w, id, value); break;
    default: break;
    }
}

// ---- extending it ----------------------------------------------------------------------------------------------------------------------
void show_extension(gui::Window& w) {
    enum { kExtend = 1103, kDuration = 1259, kPrice = 1262 };
    constexpr int32_t kUsualHours = 2;
    Game& g = game();
    Restaurant& r = *g.shown_restaurant();
    char text[64];
    const auto show_hours = [&](int32_t hours) {
        std::snprintf(text, sizeof text, "%d %s", hours, texts()[text_id::kHourSign]);
        w.set_text(kDuration, text);
    };
    if (!r.closed() && !r.pending_change()) {
        if (r.size() < 2) show_hours(kUsualHours);
        w.show(kExtend, true);
    } else {
        w.hide_now(kExtend);
        if (const int32_t left = r.building()->hours_of_work()) show_hours(left);
        else if (r.size() < 2) show_hours(kUsualHours);
    }
    int32_t price = g.cities().at<City>(r.city())->extension_cost(Work::Restaurant, r.size());
    Missions& m = *g.player(0)->missions();
    if (m.cheap_extension()) price = price * 5 / 10;
    else if (m.dear_extension()) price = half_as_much_again(price);
    std::snprintf(text, sizeof text, "%d $", price);
    w.set_text(kPrice, text);
}
} // namespace pc2::sim
