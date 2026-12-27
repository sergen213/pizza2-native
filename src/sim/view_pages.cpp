// Which page a view shows, and how the game changes from one view to another.
#include <algorithm>
#include <span>
#include "sim/branch_views.h"
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/furniture.h"
#include "sim/game.h"
#include "sim/game_queries.h"
#include "sim/game_windows.h"
#include "sim/gui_menu.h"
#include "sim/map.h"
#include "sim/person.h"
#include "sim/restaurant.h"
#include "sim/sound.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"
#include "sim/view_saves.h"
#include "sim/window_events.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
constexpr int32_t kProgram = 9;                             // no game is shown any more
bool shows_city(int32_t view) { return view == Game::CityView || view == Game::HeadquartersView || view == Game::OfficeView; }
constexpr int32_t kFirstPage = 1;

struct Page { int32_t number; Window kind; };
constexpr Page kRestaurantPages[] = {{1, Window::BranchInformation}, {2, Window::BranchStaff},       {3, Window::BranchFurnishing}, {4, Window::BranchMenu},
    {5, Window::BranchBalance},
                                     {6, Window::BranchAdvertising}, {7, Window::BranchDecorator},   {8, Window::BranchManager},
                                     {9, Window::BranchExpansion}, {11, Window::HireStaff}
                                     };
constexpr Page kTownPages[] = {{1, Window::TownInformation}, {2, Window::TownCharacters},      {3, Window::ConstructBuilding},   {4, Window::TownAims},
    {5, Window::TownBalance},
                               {6, Window::TownAdvertising}, {7, Window::WarehouseDeliveries}, {8, Window::WarehouseExpansion}, {11, Window::RentBuilding}};
constexpr Page kRivalPages[] = {{1, Window::RivalInformation}, {2, Window::RivalStaff},      {3, Window::RivalFurnishing}, {4, Window::RivalMenu},
                                {5, Window::RivalContest},     {6, Window::RivalAnnoyances}, {7, Window::RivalAttacks},    {8, Window::RivalManager}};
constexpr Page kHeadquartersPages[] = {{1, Window::TownInformation}, {2, Window::TownCharacters},     {4, Window::TownAims},
    {5, Window::TownBalance},              {6, Window::TownAdvertising},
                                       {7, Window::Syndicate},       {8, Window::HeadquartersGuards}, {9, Window::HeadquartersExpansion},
                                       {10, Window::HeadquartersInformation}, {11, Window::RentBuilding}
                                       };
constexpr Page kAdministrationPages[] = {{1, Window::TownInformation}, {2, Window::TownCharacters}, {4, Window::TownAims},      {5, Window::TownBalance},
    {6, Window::TownAdvertising},
                                         {8, Window::TownPolice},      {9, Window::HireStaff},      {11, Window::RentBuilding}, {12, Window::TownAdministration}
                                         };
constexpr Page kRecipePages[] = {{1, Window::RecipeBook},       {2, Window::CreateRecipe}, {3, Window::ContestIngredients},  {4, Window::MenuCard},
    {5, Window::AutomaticRecipes},
                                 {6, Window::ContestTask}, {7, Window::CreateContestRecipe}, {8, Window::RecipeIngredients}, {10, Window::ContestIngredients}};
constexpr int32_t kGlossary = 6;
constexpr Page kStatisticsPages[] = {{1, Window::StatisticsBranches}, {2, Window::StatisticsStaff}, {3, Window::StatisticsRecipes},
    {4, Window::StatisticsBalance}, {5, Window::StatisticsCompanies}};
constexpr Page kGlossaryPages[] = {{0, Window::GlossaryPersons}, {1, Window::GlossaryHouses}, {2, Window::GlossaryBuildings}, {3, Window::GlossaryIcons}};
constexpr int32_t kLoadGame = 1;
constexpr Page kOptionPages[] = {{2, Window::SaveGame}, {3, Window::SoundOptions}, {4, Window::GraphicOptions}, {5, Window::GameOptions}};

// Every number that the game sets is in the table. With another one the original takes the game object for the window.
Window kind_of(std::span<const Page> pages, int32_t number) { return std::ranges::find(pages, number, &Page::number)->kind; }

uint32_t open_page(Game& g, Window kind) {
    uint32_t number;
    gui::Window* const w = window_ports().open(kind, number);
    fill_page(kind, *w);                                    // the last page is still there
    g.page() = w;
    return number;
}
uint32_t open_page(Game& g, std::span<const Page> pages) {
    if (g.dialog()) close_dialog(g);
    return open_page(g, kind_of(pages, g.page_number(g.view())));
}
uint32_t open_subject_page(Game& g) {
    const uint32_t number = open_subject(g, Subject(g.subject()));
    g.page() = window_ports().menu().find(int32_t(number));
    return number;
}

Subject subject_of(Game& g, Building& b) {
    const bool own = b.company() == g.own_player_company();
    switch (b.type()) {
    case BuildingType::Restaurant: return b.hours_of_work() ? Subject::BuildingSite : own ? Subject::Restaurant : Subject::RivalRestaurant;
    case BuildingType::Warehouse: return b.hours_of_work() ? Subject::BuildingSite : own ? Subject::Warehouse : Subject::RivalWarehouse;
    case BuildingType::Police: return Subject::PoliceStation;
    case BuildingType::Supplier: return Subject::Supplier;
    case BuildingType::Jail: return Subject::Jail;
    case BuildingType::Stadium: return Subject::Stadium;
    case BuildingType::BuildingSite: return Subject::BuildingSite;
    case BuildingType::Poster: return b.company() == -1 ? Subject::FreePoster : Subject::RentedPoster;
    case BuildingType::Headquarters: return Subject::RivalHeadquarters;
    default: return Subject::PublicBuilding;
    }
}
Subject subject_of(Game& g, Person& p) {
    const int32_t own = g.own_player_company();
    switch (p.role()) {
    case Role::Official: return Subject::Official;
    case Role::JobSeeker: {                                 // was dismissed, or looks for the first job
        Employee& e = *g.staff().at<Employee>(p.employee());
        if (g.played_city().find_applicant(&e)) return Subject::Applicant;
        return e.company() == own ? Subject::Employee : e.company() == -1 ? Subject::Applicant : Subject::RivalEmployee;
    }
    case Role::Cook:
    case Role::Manager:
    case Role::Waiter:
    case Role::ErrandBoy: {
        const int32_t company = g.staff().at<Employee>(p.employee())->company();
        return company == -1 ? Subject::Applicant : company == own ? Subject::Employee : Subject::RivalEmployee;
    }
    case Role::Punk: return Subject::Criminal;
    case Role::Guard: return p.hired_by() == -1 ? Subject::UnemployedGuard : p.hired_by() == own ? Subject::Guard : Subject::RivalGuard;
    case Role::Mayor: return Subject::Mayor;
    case Role::Rat:
    case Role::Cockroach:
    case Role::Woodworm: return Subject::Vermin;
    case Role::Gangster:
    case Role::Thug:
    case Role::Courier: return p.hired_by() == own ? Subject::OwnCriminal : Subject::Criminal;
    default: return Subject::Guest;
    }
}
Subject subject_of(Furniture& f) {
    switch (f.kind()) {
    case int32_t(FurnitureKind::Oven): return Subject::Oven;
    case int32_t(FurnitureKind::IngredientBox): return Subject::Stock;
    default: return Subject::Furniture;
    }
}
} // namespace

uint32_t open_subject(Game& g, Subject subject) {
    constexpr Window kWindows[] = {Window::AssignCriminals, Window::SelectedCriminal, Window::WarehouseInformation, Window::SelectedRivalWarehouse,
        Window::SelectedRivalHeadquarters, Window::Mayor,
        Window::HireCriminals, Window::PosterAdvertising, Window::Stadium, Window::WarehouseSupplier, Window::SelectedFurniture,
        Window::SelectedJobSeekingGuard, Window::SelectedRivalGuard,
        Window::HireStaff, Window::SelectedGuest, Window::CivilServant, Window::SelectedOwnCriminal, Window::SelectedPublicBuilding, Window::SelectedOwnGuard,
        Window::UnderConstruction,
        Window::SelectedRivalBranch, Window::WarehouseStock, Window::SelectedRivalEmployee, Window::Pests, Window::RivalPosterAdvertising,
        Window::SelectedBranch, {}, Window::PoliceStation,
        Window::SelectedEmployee, Window::WarehouseDeliveries, Window::WarehouseExpansion, Window::SelectedOven};
    if (g.dialog()) close_dialog(g);
    if (uint32_t(subject) - 1 >= std::size(kWindows) || kWindows[int32_t(subject) - 1] == Window{}) {
        g.page_state() = int32_t(subject);
        return address_of(&g);                              // as in the original; no window has this number
    }
    const Window kind = kWindows[int32_t(subject) - 1];
    uint32_t number;
    gui::Window& w = *window_ports().open(kind, number);
    if (kind == Window::HireStaff) fill_hire_staff(w, true);
    else fill_page(kind, w);
    g.page_state() = int32_t(subject);
    return number;
}
int32_t show_subject(Game& g, Building* building, Person* person, Furniture* furniture, bool again) {
    constexpr int32_t kSubjectTab = 1021;
    // a second click
    if (building && building == g.shown_building().get()) return building->type() == BuildingType::Restaurant ? int32_t(BuildingType::Restaurant) : 0;
    if (!again && person && person == g.shown_person().get()) return 0;
    if (furniture && furniture == g.shown_furniture().get()) return 0;
    close_page(g);
    Subject subject{};
    const auto choose = [&](Building* b, Person* p, Furniture* f) {
        g.shown_building() = b;
        g.shown_person() = p;
        g.shown_furniture() = f;
        g.person_was_chosen() = 1;
    };
    if (building) {
        subject = subject_of(g, *building);
        choose(building, nullptr, nullptr);
    }
    if (person) {
        subject = subject_of(g, *person);
        choose(nullptr, person, nullptr);
    }
    gui::MenuSystem& menu = window_ports().menu();
    const int32_t view = g.view();
    uint32_t tabs = 0;
    const auto change_page = [&](int32_t of_view) {
        g.last_page_number(of_view) = g.page_number(of_view);
        g.page_number(of_view) = kSubjectPage;
    };
    if (view == Game::CityView) {
        change_page(Game::CityView);
        mark_tab(Game::CityView, *g.tabs());
    } else if (view == Game::HeadquartersView || view == Game::OfficeView) {          // to the first view, which has the pages for this
        close_tabs(g);
        change_page(Game::CityView);
        g.tabs() = window_ports().open(Window::TownTabs, tabs);
        mark_tab(Game::CityView, *g.tabs());
    } else if (view == Game::RestaurantView) change_page(Game::RestaurantView);
    if (furniture) {
        subject = subject_of(*furniture);
        choose(nullptr, nullptr, furniture);
    }
    gui::Window& bar = *g.tabs();
    bar.press(kSubjectTab, true);
    bar.lock(kSubjectTab, true);
    bar.show(kSubjectTab, true);
    g.subject() = int32_t(subject);
    if (view == Game::RestaurantView) menu.show(int32_t(open_restaurant_page(g)));
    else if (shows_city(view)) {
        g.view() = Game::CityView;
        menu.show(int32_t(open_town_page(g, false)));
        if (view != Game::CityView) menu.show(int32_t(tabs));
    }
    return 0;
}

static void close(Ptr<gui::Window>& place) {
    gui::Window* const w = place.get();
    place = nullptr;
    window_ports().menu().close(w);
}
void close_tabs(Game& g) { close(g.tabs()); }
void close_main_window(Game& g) { close(g.main_window()); }
void close_all_windows(Game& g, int32_t before_view) {
    if (before_view == g.view()) return;
    close(g.main_window());
    close(g.tabs());
    close(g.page());
    close(g.dialog());
}
void close_page(Game& g) { close(g.page()); }
uint32_t open_restaurant_page(Game& g) {
    g.page_state() = 0;
    const int32_t page = g.page_number(g.view());
    if (page == kSubjectPage) {
        if (g.dialog()) close_dialog(g);
        return open_subject_page(g);
    }
    if (kind_of(kRestaurantPages, page) != Window::BranchExpansion || !g.shown_restaurant()->closed()) return open_page(g, kRestaurantPages);
    if (g.dialog()) close_dialog(g);
    uint32_t number;                                        // it is being extended
    gui::Window* const w = window_ports().open(Window::UnderConstruction, number);
    g.shown_building() = g.shown_restaurant()->building();
    fill_page(Window::UnderConstruction, *w);
    g.page() = w;
    return number;
}
uint32_t open_town_page(Game& g, bool marks_tab) {
    constexpr int32_t kDeliveries = 7, kExpansion = 8;
    g.page_state() = 0;
    if (const int32_t page = g.page_number(g.view()); (page == kDeliveries || page == kExpansion) && !g.shown_building()) { // these are about a warehouse
        g.last_page_number(Game::CityView) = g.page_number(Game::CityView); // of this view, whichever is shown
        g.page_number(Game::CityView) = kFirstPage;
    }
    if (Building* const b = g.shown_building().get()) {
        Sound& sound = window_ports().sound();
        if (b->hours_of_work()) sound.play_building(int32_t(BuildingType::BuildingSite), 0);
        else if (b->type() != BuildingType::Headquarters) sound.play_building(int32_t(b->type()), 0);
        else sound.play_building(int32_t(BuildingType::Headquarters), g.company_or_none(b->company())->level());
    }
    uint32_t number;
    if (g.page_number(g.view()) == kSubjectPage) {
        if (g.dialog()) close_dialog(g);
        number = open_subject_page(g);
    } else number = open_page(g, kTownPages);
    if (marks_tab) mark_tab(g.view(), *g.tabs());
    return number;
}
uint32_t open_rival_page(Game& g) {
    g.page_state() = 0;
    return open_page(g, kRivalPages);
}
Window headquarters_page(Game& g) { return kind_of(kHeadquartersPages, g.page_number(Game::HeadquartersView)); }
uint32_t open_headquarters_page(Game& g) {
    g.page_state() = 0;
    return open_page(g, kHeadquartersPages);
}
uint32_t open_administration_page(Game& g) {
    g.page_state() = 0;
    return open_page(g, kAdministrationPages);
}
uint32_t open_recipe_page(Game& g) { return open_page(g, kRecipePages); }
uint32_t open_statistics_page(Game& g) {
    const uint32_t number = g.page_number(g.view()) == kGlossary ? (g.dialog() ? close_dialog(g) : void(),
        open_page(g, kind_of(kGlossaryPages, g.glossary_topic()))) : open_page(g, kStatisticsPages);
    window_ports().menu().put_to_front(g.tabs() ? g.tabs()->number : -1);
    return number;
}
uint32_t open_options_page(Game& g) {
    if (g.page_number(g.view()) != kLoadGame) return open_page(g, kOptionPages);
    if (g.dialog()) close_dialog(g);
    if (has_saved_games()) return open_page(g, Window::LoadGame);
    show_message(g, kNothingToLoad, texts()[text_id::kAttention], texts()[text_id::kNoSavedGames], g.main_window().get());
    g.page() = g.dialog();                                  // closed twice later, which does no harm
    return 0;                                               // the original returns the address of the game: no window has that number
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
        if (g.view() != Game::RestaurantView) {
            g.shown_restaurant() = r;
            window_ports().sound().choose_music();
            change_view(g, Game::RestaurantView, 1);
            return;
        }
    } else if (!shows_city(g.view())) {
        change_view(g, Game::CityView, 1);
        return;
    }
    show_subject(g, nullptr, &p, nullptr, true);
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
    if (map) map->redraw_ghost();                           // the picture that hangs on the mouse
    g.placed_type() = -1;
    if (map) map->is_placing() = 0;
    g.can_be_placed() = 0;
}
} // namespace pc2::sim
