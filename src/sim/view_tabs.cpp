// The rows of tabs beside the pages of a view.
#include <initializer_list>
#include <span>
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/game.h"
#include "sim/game_windows.h"
#include "sim/gui_menu.h"
#include "sim/menu_windows.h"
#include "sim/new_list.h"
#include "sim/player.h"
#include "sim/restaurant.h"
#include "sim/texts.h"
#include "sim/warehouse.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
struct Tab { int32_t id, page; };
constexpr int32_t kAdvertisingLevel = 3;                    // of the headquarters: advertising for the whole company

// Presses the tab of the shown page. A pressed one is locked.
struct Tabs {
    gui::Window& w;
    Game& g = game();
    const int32_t page = g.page_number(g.view());
    const int32_t level = g.played_city().headquarters_level()[g.own_player_company()];

    void begin(std::initializer_list<int32_t> ids) {
        w.remove_groups();
        w.add_group(gui::Group::Kind::OneDown, {ids.begin(), ids.size()});
    }
    void mark(Tab t) {
        w.press(t.id, t.page == page);
        w.lock(t.id, t.page == page);
    }
    void mark(Tab t, bool is_there) {
        mark(t);
        w.show(t.id, is_there);
    }
    void take_away(int32_t id) {
        w.press(id, false);
        w.hide_now(id);
    }
    void mark_advertising(Tab t) {
        if (g.company(g.own_company())->level() < kAdvertisingLevel) take_away(t.id);
        else mark(t, level > 0);
    }
};
bool has_empty_restaurant(City& c) { return WorkList(c.empty_restaurants())->count > 0; }
bool has_empty_warehouse(City& c) { return WorkList(c.empty_warehouses())->count > 0; }
bool has_empty_building(City& c) {
    const bool restaurant = has_empty_restaurant(c);
    return has_empty_warehouse(c) || restaurant;
}
bool is_type(const Ptr<Building>& b, BuildingType t) { return b && b->type() == t; }
bool shows_building_site(Game& g) {
    constexpr int32_t kBuildingSite = 20;                   // what was clicked
    return g.subject() == kBuildingSite;
}

void go_to_page(Game& g, int32_t page) {
    const int32_t view = g.view();
    g.last_page_number(view) = g.page_number(view);
    g.page_number(view) = page;
}
// A click before this one may have made the user forget it; the original crashes then.
void show_shown_building(Game& g) { if (Building* const b = g.shown_building().get()) b->show(); }
void forget_person(Game& g) {
    g.shown_person() = nullptr;
    g.person_was_chosen() = 1;
}
const Tab* find(std::span<const Tab> tabs, int32_t id) {
    for (const Tab& t : tabs) if (t.id == id) return &t;
    return nullptr;
}
void show(uint32_t number) { window_ports().menu().show(int32_t(number)); }
void show_town_page(Game& g) {
    close_page(g);
    show(open_town_page(g, false));
}
void show_headquarters_page(Game& g) {
    close_page(g);
    show(open_headquarters_page(g));
}
void show_administration_page(Game& g) {
    close_page(g);
    show(open_administration_page(g));
}
} // namespace

// ---- the city: every building, or the one that was clicked --------------------------------------------------------------------------
namespace town {
constexpr Tab kInformation{1012, 1}, kCharacters{1022, 2}, kAims{1025, 4}, kBalance{1016, 5}, kAdvertising{1017, 6}, kDeliveries{1028, 7}, kExpansion{1027, 8},
    kSubject{1021, 10}, kRent{1026, 11};
constexpr Tab kGeneral[] = {kInformation, kCharacters, kBalance, kAdvertising};
constexpr Tab kAboutBuilding[] = {kSubject, kDeliveries, kExpansion};
}
void mark_town_tabs(gui::Window& w) {
    using namespace town;
    Tabs t{w};
    t.begin({kInformation.id, kCharacters.id, kRent.id, kAims.id, kBalance.id, kAdvertising.id, kSubject.id, kExpansion.id, kDeliveries.id});
    t.mark(kInformation);
    t.mark(kCharacters);
    t.mark(kRent, has_empty_building(t.g.played_city()));
    t.mark(kAims);
    t.mark(kBalance, t.level > 0);
    t.mark_advertising(kAdvertising);
    const bool shows_subject = t.page == kSubject.page;
    t.mark(kSubject, shows_subject);
    const Ptr<Building> b = t.g.shown_building();
    if (is_type(b, BuildingType::Warehouse) && !b->hours_of_work() && b->company() == t.g.own_player_company()) {
        t.mark(kDeliveries, true);
        constexpr int32_t kLargest = 2;
        t.mark(kExpansion, t.g.company_or_none(b->company())->warehouses().at<Warehouse>(b->premises())->level() < kLargest);
        w.show(kSubject.id, true);
        return;
    }
    for (const Tab& tab : {kExpansion, kDeliveries}) {
        w.lock(tab.id, true);
        w.show(tab.id, false);
    }
    w.show(kSubject.id, shows_subject);
}
void on_town_tabs_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    using namespace town;
    if (note == gui::Note::Answer && id == kTabsHaveChanged) mark_town_tabs(w);
    if (note != gui::Note::Button) return;
    Game& g = game();
    forget_person(g);
    const auto change = [&](int32_t page) {
        go_to_page(g, page);
        mark_town_tabs(*g.tabs());
    };
    if (const Tab* const t = find(kAboutBuilding, id)) change(t->page);
    else if (const Tab* const any = find(kGeneral, id)) {
        g.shown_building() = nullptr;
        change(any->page);
    } else if (id == kRent.id) {
        g.shown_building() = nullptr;
        City& c = g.played_city();
        const bool is_there = has_empty_restaurant(c) || has_empty_warehouse(c);
        change(is_there ? kRent.page : kInformation.page);
    } else if (id == kAims.id) {
        go_to_page(g, kAims.page);
        g.shown_building() = nullptr;
        mark_town_tabs(*g.tabs());
        constexpr int32_t kLookAtAims = Player::Tasks::kTutorialEnd - 1;
        Player::Tasks& tasks = *g.player(0)->tasks();
        if (!tasks.is_over() && tasks.tutorial_step() == kLookAtAims) {
            tasks.tutorial_step() = Player::Tasks::kTutorialEnd;
            show_tutorial(g, false);
        }
    } else return;
    show_town_page(g);
}

// ---- the headquarters --------------------------------------------------------------------------------------------------------------------
namespace headquarters {
constexpr Tab kInformation{1012, 1}, kCharacters{1022, 2}, kAims{1024, 4}, kBalance{1025, 5}, kAdvertising{1017, 6}, kSyndicate{1027, 7}, kGuards{1029, 8},
    kExpansion{1026, 9}, kSubject{1021, 10},
    kRent{1030, 11};
constexpr Tab kGeneral[] = {kInformation, kCharacters, kAims, kBalance, kAdvertising, kRent};
}
void mark_headquarters_tabs(gui::Window& w) {
    using namespace headquarters;
    constexpr int32_t kGuardsLevel = 2, kSyndicateLevel = 4, kHighestLevel = 6;
    Tabs t{w};
    t.begin({kInformation.id, kCharacters.id, kRent.id, kAims.id, kBalance.id, kAdvertising.id, kSyndicate.id, kGuards.id, kExpansion.id, kSubject.id});
    t.mark(kInformation);
    t.mark(kCharacters);
    t.mark(kRent, has_empty_building(t.g.played_city()));
    t.mark(kAims);
    t.mark(kBalance, t.level > 0);
    t.mark_advertising(kAdvertising);
    if (!is_type(t.g.shown_building(), BuildingType::Headquarters)) {
        for (const Tab& tab : {kSyndicate, kGuards, kExpansion, kSubject}) w.show(tab.id, false);
        return;
    }
    const bool is_ready = !shows_building_site(t.g);
    t.mark(kSyndicate, is_ready && t.level >= kSyndicateLevel);
    t.mark(kGuards, is_ready && t.level >= kGuardsLevel);
    t.mark(kExpansion, is_ready && t.g.company(t.g.own_company())->headquarters() && t.level < kHighestLevel);
    w.press(kSubject.id, t.page == kSubject.page);
    w.show(kSubject.id, true);
}
void on_headquarters_tabs_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    using namespace headquarters;
    if (note == gui::Note::Answer && id == kTabsHaveChanged) mark_headquarters_tabs(w);
    if (note != gui::Note::Button) return;
    Game& g = game();
    const auto change = [&](int32_t page) {
        go_to_page(g, page);
        forget_person(g);
    };
    if (const Tab* const t = find(kGeneral, id)) {
        change(t->page);
        g.shown_building() = nullptr;
        g.subject() = 0;
        mark_headquarters_tabs(*g.tabs());
        show_headquarters_page(g);
        return;
    }
    // About the headquarters: the map moves there as well, the authors were not sure when.
    if (id == kSubject.id) {
        change(kSubject.page);
        mark_headquarters_tabs(*g.tabs());
        close_page(g);
        const uint32_t number = open_headquarters_page(g);
        show_shown_building(g);
        show(number);
    } else if (id == kExpansion.id || id == kSyndicate.id || id == kGuards.id) {
        change(id == kExpansion.id ? kExpansion.page : id == kSyndicate.id ? kSyndicate.page : kGuards.page);
        mark_headquarters_tabs(*g.tabs());
        show_shown_building(g);
        show_headquarters_page(g);
    }
}

// ---- the city's administration ----------------------------------------------------------------------------------------------------------
namespace administration {
constexpr Tab kInformation{1012, 1}, kCharacters{1022, 2}, kAims{1025, 4}, kBalance{1016, 5}, kAdvertising{1017, 6}, kPolice{1026, 8}, kStaff{1027, 9},
    kRent{1028, 11}, kSubject{1021, 12};
constexpr Tab kGeneral[] = {kInformation, kCharacters, kAims, kBalance, kAdvertising, kRent};
}
void mark_administration_tabs(gui::Window& w) {
    using namespace administration;
    constexpr int32_t kPoliceLevel = 2;                     // to give the police money
    Tabs t{w};
    t.begin({kInformation.id, kCharacters.id, kRent.id, kAims.id, kBalance.id, kAdvertising.id, kPolice.id, kStaff.id, kSubject.id});
    t.mark(kInformation);
    t.mark(kCharacters);
    t.mark(kRent, has_empty_building(t.g.played_city()));
    t.mark(kAims);
    t.mark(kBalance, t.level > 0);
    t.mark_advertising(kAdvertising);
    if (!is_type(t.g.shown_building(), BuildingType::Administration)) {
        for (const Tab& tab : {kPolice, kStaff, kSubject}) w.show(tab.id, false);
        return;
    }
    t.mark(kPolice, t.g.played_city().police_stations() > 0 && t.level >= kPoliceLevel);
    t.mark(kStaff);
    w.press(kSubject.id, t.page == kSubject.page);
    w.show(kSubject.id, true);
}
void on_administration_tabs_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    using namespace administration;
    if (note == gui::Note::Answer && id == kTabsHaveChanged) mark_administration_tabs(w);
    if (note != gui::Note::Button) return;
    Game& g = game();
    if (const Tab* const t = find(kGeneral, id)) {
        go_to_page(g, t->page);
        forget_person(g);
        g.shown_building() = nullptr;
        g.subject() = 0;
        mark_administration_tabs(*g.tabs());
        show_administration_page(g);
    } else if (id == kSubject.id) {
        forget_person(g);
        go_to_page(g, kSubject.page);
        mark_administration_tabs(*g.tabs());
        close_page(g);
        const uint32_t number = open_administration_page(g);
        show_shown_building(g);
        show(number);
    } else if (id == kPolice.id) {
        go_to_page(g, kPolice.page);
        forget_person(g);
        mark_administration_tabs(*g.tabs());
        show_shown_building(g);
        show_administration_page(g);
    } else if (id == kStaff.id) {
        constexpr int32_t kAttention = 22, kNobodyThere = 376, kNoRestaurant = 396;    // phrases
        forget_person(g);
        const int32_t problem = !g.company(g.own_company())->restaurants().count ? kNoRestaurant : !g.played_city().count_applicants(Profession::Any)
            ? kNobodyThere : 0;
        if (problem) {
            mark_administration_tabs(*g.tabs());
            show_message(g, kHelpWasRead, texts()[kAttention], texts()[problem], nullptr);
            return;
        }
        go_to_page(g, kStaff.page);
        show_shown_building(g);
        mark_administration_tabs(*g.tabs());
        show_administration_page(g);
    }
}

// ---- a restaurant ---------------------------------------------------------------------------------------------------------------------------
namespace {
constexpr Tab kRestaurantTabs[] = {{1012, 1}, {1013, 2}, {1014, 3}, {1015, 4}, {1016, 5}, {1017, 6}, {1018, 7}, {1019, 8}, {1022, 9}};
constexpr int32_t kManagerLevel = 3;                        // of the headquarters: orders for the managers
}
void mark_restaurant_tabs(gui::Window& w) {
    constexpr int32_t kExpansionPage = 9, kHiringPage = 11, kLargest = 2;
    constexpr Tab kSubject{1021, 10};
    const auto& [kInformation, kStaff, kFurnishing, kMenu, kBalance, kAdvertising, kDecorator, kManager, kExpansion] = kRestaurantTabs;
    Restaurant& r = *game().shown_restaurant();
    const bool is_open = !r.pending_change() && !r.closed();
    if (!is_open) {                                         // there is nothing to see but the building work
        Game& g = game();
        g.last_page_number(Game::RestaurantView) = g.page_number(Game::RestaurantView);
        g.page_number(Game::RestaurantView) = kExpansionPage;
    }
    Tabs t{w};
    t.begin({kInformation.id, kStaff.id, kFurnishing.id, kMenu.id, kBalance.id, kAdvertising.id, kDecorator.id, kManager.id, kExpansion.id, kSubject.id});
    t.mark(kInformation, is_open);
    const bool shows_staff = t.page == kStaff.page || t.page == kHiringPage;
    w.press(kStaff.id, shows_staff);
    w.lock(kStaff.id, shows_staff);
    w.show(kStaff.id, is_open);
    t.mark(kFurnishing, is_open);
    t.mark(kMenu, is_open);
    for (const Tab& tab : {kBalance, kAdvertising, kDecorator}) t.mark(tab, is_open && t.level > 0);
    t.mark(kManager, is_open && t.level >= kManagerLevel && r.count_staff(uint32_t(Profession::Manager)) > 0);
    if (r.size() < kLargest) t.mark(kExpansion, t.level > 0);
    else t.take_away(kExpansion.id);
    t.mark(kSubject, t.page == kSubject.page);
}
void on_restaurant_tabs_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    if (note == gui::Note::Answer && id == kRestaurantTabsHaveChanged) mark_restaurant_tabs(w);
    const Tab* const t = note == gui::Note::Button ? find(kRestaurantTabs, id) : nullptr;
    if (!t) return;
    Game& g = game();
    // a rival's restaurant was opened since the click; the original looks for these tabs there, and crashes
    if (&w != g.tabs().get()) return;
    if (!g.shown_restaurant()) return;                      // the last one was given up, and the view changes; the original crashes
    g.shown_furniture() = nullptr;
    forget_person(g);
    go_to_page(g, t->page);
    mark_restaurant_tabs(*g.tabs());
    close_page(g);
    show(open_restaurant_page(g));
}

// ---- a rival's restaurant ------------------------------------------------------------------------------------------------------------------
namespace {
constexpr Tab kRivalTabs[] = {{1012, 1}, {1013, 2}, {1014, 3}, {1015, 4}, {1022, 5}, {1023, 6}, {1024, 7}, {1025, 8}};
}
void mark_rival_tabs(gui::Window& w) {
    constexpr Tab kSubject{1021, 10};
    const auto& [kInformation, kStaff, kFurnishing, kMenu, kContest, kAnnoyances, kAttacks, kManager] = kRivalTabs;
    constexpr int32_t kAnnoyancesLevel = 2, kAttacksLevel = 4;
    Tabs t{w};
    t.begin({kInformation.id, kStaff.id, kFurnishing.id, kMenu.id, kContest.id, kAnnoyances.id, kAttacks.id, kManager.id, kSubject.id});
    for (const Tab& tab : {kInformation, kStaff, kFurnishing, kMenu}) t.mark(tab);
    t.mark(kContest, t.level > 0);
    t.mark(kAnnoyances, t.level >= kAnnoyancesLevel);
    t.mark(kAttacks, t.level >= kAttacksLevel);
    Restaurant* const r = t.g.shown_restaurant().get();
    t.mark(kManager, t.level >= kManagerLevel && r && r->count_staff(uint32_t(Profession::Manager)) > 0);
    t.mark(kSubject, t.page == kSubject.page);
}
void on_rival_tabs_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    const Tab* const t = note == gui::Note::Button ? find(kRivalTabs, id) : nullptr;
    if (!t) return;
    Game& g = game();
    if (&w != g.tabs().get()) return;                       // the same the other way round
    go_to_page(g, t->page);
    mark_rival_tabs(*g.tabs());
    close_page(g);
    show(open_rival_page(g));
}

// ---- views whose tabs do what they say elsewhere -------------------------------------------------------------------------------------------
void mark_recipe_tabs(gui::Window& w) {
    constexpr Tab kBook{1012, 1}, kCreate{1022, 2}, kContestIngredients{1023, 3}, kMenu{1024, 4}, kAutomatic{1025, 5}, kContestTask{1027, 6},
        kContestRecipe{1028, 7}, kIngredients{1029, 8}, kSubject{1026, 10};
    enum { kDelete = 1070, kRedo, kUndo, kPizza = 1080, kPizzaPicture = 1082 };      // of the main window
    constexpr int32_t kNoContest = -1, kNotOurs = -1;
    Tabs t{w};
    t.begin({kBook.id, kCreate.id, kContestIngredients.id, kMenu.id, kAutomatic.id, kContestTask.id, kContestRecipe.id, kIngredients.id, kSubject.id});
    Company& own = *t.g.company(t.g.own_company());
    const bool is_in_contest = own.contest_entry() > kNoContest;
    for (const Tab& tab : {kBook, kCreate, kContestIngredients, kMenu}) t.mark(tab);
    t.mark(kAutomatic, t.level > 0);
    for (const Tab& tab : {kContestTask, kContestRecipe, kIngredients}) t.mark(tab, is_in_contest);
    t.mark(kSubject, t.page == kSubject.page);

    gui::Window& main = *t.g.main_window();
    const bool is_about_contest = t.page >= kContestTask.page && t.page <= kIngredients.page;
    if (t.page != kSubject.page && own.position_of_recipe(t.g.shown_recipe().get()) == kNotOurs && !is_about_contest)
        main.notify(kShowRecipe, gui::Note::Answer, uint32_t(-1));
    const bool creates = t.page == kCreate.page || t.page == kContestRecipe.page;
    if (creates) for (const Tab& tab : {kBook, kCreate, kContestIngredients, kMenu, kAutomatic, kContestTask, kContestRecipe, kIngredients})
        w.set_help(tab.id, 1, nullptr);
    for (const int32_t id : {kDelete, kRedo, kUndo}) {
        if (creates) main.show(id, true);
        else main.hide_now(id);
    }
    main.set_feels_mouse(kPizzaPicture, creates);
    main.set_feels_mouse(kPizza, creates);
    main.set_help(kPizza, creates, nullptr);
    if (!creates) menu_ports().holds_ingredient() = 0;
}
void mark_statistics_tabs(gui::Window& w) {
    constexpr Tab kBranches{1000, 1}, kStaff{1001, 2}, kRecipes{1002, 3}, kBalance{1003, 4}, kCompanies{1004, 5}, kGlossary{1005, 6};
    Tabs t{w};
    t.begin({kCompanies.id, kStaff.id, kBranches.id, kRecipes.id, kBalance.id, kGlossary.id});
    t.mark(kCompanies, t.level > 0);
    for (const Tab& tab : {kStaff, kBranches, kRecipes, kBalance, kGlossary}) t.mark(tab);
    t.g.main_window()->notify(kStatisticsPageChanges, gui::Note::Answer);
}
void mark_option_tabs(gui::Window& w) {
    constexpr Tab kLoad{1009, 1}, kSave{1012, 2}, kSound{1011, 3}, kPictures{1008, 4}, kGame{1013, 5};
    Tabs t{w};
    t.begin({kLoad.id, kSave.id, kSound.id, kPictures.id, kGame.id});
    for (const Tab& tab : {kLoad, kSave, kSound, kPictures, kGame}) t.mark(tab);
}
} // namespace pc2::sim
