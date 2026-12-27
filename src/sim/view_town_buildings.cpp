// The pages for a building that the user wants to build or to rent.
#include <algorithm>
#include <cstdio>
#include "sim/building.h"
#include "sim/city.h"
#include "sim/host.h"
#include "sim/map_view.h"
#include "sim/new_list.h"
#include "sim/original_sort.h"
#include "sim/restaurant.h"
#include "sim/rivals.h"
#include "sim/text_numbers.h"
#include "sim/view_pages_town.h"
#include "sim/view_town_internal.h"
#include "sim/warehouse.h"

namespace pc2::sim {
namespace {
constexpr int32_t kHelp = 8000;
constexpr int32_t kMostPlaces = 20;                         // of restaurants, and of warehouses
constexpr int32_t kTooManyRestaurants = 171, kTooManyWarehouses = 172; // phrases
void use_up_first(std::initializer_list<int32_t*> counters) { // of the rewards and punishments that counted for a price
    for (int32_t* const c : counters) if (*c) {
        --*c;
        return;
    }
}
} // namespace

void show_neighbours(gui::Window& w, int32_t id) {
    constexpr int32_t kRadius = 120;
    Game& g = game();
    if (!g.shown_building()) return;
    int32_t counts[kGuestGroups];
    count_guests_near(g, *g.shown_building(), kRadius, counts);
    show_guests_near(w, id, counts);
}

// ---- building ------------------------------------------------------------------------------------------------------------------------
namespace site {
enum { kTimeTitle = 1075, kCancel = 1079, kTotal = 1081, kTime, kNeighbours = 1087, kConversionTitle = 8033, kPriceTitle, kConversion, kPrice, kName, kLine,
    kText, kKinds, kPictures = 8057 };
enum Kind : int32_t { kRestaurant, kWarehouse, kHeadquarters, kPolice, kKindCount };
constexpr int32_t kTitle = 372;                             // phrase
struct KindInfo { Work work; int32_t hours; Mission mission; };
constexpr KindInfo kKind[kKindCount] = {{Work::Restaurant, 2, Mission::BuildRestaurant}, {Work::Warehouse, 3, Mission::BuildWarehouse},
    {Work::Headquarters, 4, Mission::BuildHeadquarters}, {Work::PoliceStation, 5, Mission::BuildPoliceStation}};

static void show_kind(Game& g, gui::Window& w, int32_t kind) {
    auto& state = town_view_state().site;
    Building& b = *g.shown_building();
    constexpr int32_t kFirstText = 379, kFirstName = 383;   // phrases
    show_phrase(w, kText, kFirstText + kind);
    show_phrase(w, kName, kFirstName + kind);
    show_count(w, kTime, kKind[kind].hours, text_id::kHours);
    const City::Quote quote = g.city(b.city())->quote(b, kKind[kind].work, g.own_player_company());
    state.tenth = quote.conversion / 10;
    state.cost = quote.price;
    show_number(w, kTotal, quote.price);
    show_number(w, kPrice, quote.price - quote.conversion);
    show_number(w, kConversion, quote.conversion);
}
static void hide_details(gui::Window& w) { hide_all(w, {kText, kLine, kTimeTitle, kTime, kConversionTitle, kConversion, kPriceTitle, kName, kPrice, kTotal}); }
static void show_details(Game& g, gui::Window& w) {
    show_all(w, {kText, kLine, kTimeTitle, kTime, kConversionTitle, kConversion, kPriceTitle, kName, kPrice, kTotal});
    show_kind(g, w, town_view_state().site.shown);
}
static void choose(Game& g, int32_t kind) {
    constexpr int32_t kBuildHeadquarters = 8;               // step of the tutorial
    constexpr int32_t kMostPoliceStations = 5;
    auto& state = town_view_state().site;
    Company& own = own_company(g);
    if (kind == kHeadquarters) {
        if (own.headquarters()) return refuse(g, kTitle, text_id::kHasHeadquartersAlready);
        // then a question cannot open
        if (Goals& t = tasks(g); !t.is_over() && t.tutorial_step() < kBuildHeadquarters) refuse(g, kAttention, text_id::kTutorialIsWaiting);
    } else if (kind == kPolice && g.shown_building()->type() != BuildingType::Residence) return refuse(g, kTitle, text_id::kPoliceNeedsHouse);
    state.chosen = state.shown = kind;
    if (kind == kRestaurant && own.restaurants().live >= kMostPlaces) return refuse(g, kTitle, kTooManyRestaurants);
    if (kind == kWarehouse && own.warehouses().live >= kMostPlaces) return refuse(g, kTitle, kTooManyWarehouses);
    if (kind == kPolice && g.played_city().count(BuildingType::Police) >= kMostPoliceStations) return refuse(g, kTitle, text_id::kEnoughPoliceStations);
    if (state.cost <= own.money()) question(g, kBuild, kTitle, texts()[text_id::kReallyBuildHere]);
    else refuse(g, kTitle, kNoMoney);
}
static void build(Game& g) {
    constexpr int32_t kBuildHeadquarters = 8;
    auto& state = town_view_state().site;
    Company& own = own_company(g);
    if (!own.pay(Expense::Building, float(state.cost), true, kAll)) return refuse(g, kTitle, kNoMoney);
    Building& b = *g.shown_building();
    City& town = g.played_city();
    b.price() = state.cost;
    tell_main_window(g, kWorkBegan);
    if (const int32_t kind = state.chosen; kind >= 0 && kind < kKindCount) {
        town.start_work(b, kKind[kind].work, g.own_player_company(), BuildingType::Any, -1);
        if (kind == kHeadquarters) own.headquarters() = &b;
        missions(g).note(kKind[kind].mission);
        Missions& m = missions(g);
        if (kind == kRestaurant) use_up_first({&m.free_restaurant(), &m.cheap_restaurant(), &m.dear_restaurant()});
        else if (kind == kWarehouse) use_up_first({&m.free_warehouse(), &m.dear_warehouse()});
        else if (kind == kHeadquarters) {
            if (Goals& t = tasks(g); !t.is_over() && t.tutorial_step() == kBuildHeadquarters) {
                ++t.tutorial_step();
                show_tutorial(g, false);
            }
            use_up_first({&m.free_headquarters(), &m.cheap_headquarters(), &m.dear_headquarters()});
        }
    }
    state.chosen = 0;
}
} // namespace site
void fill_construct_building(gui::Window& w) {
    for (int32_t i = 0; i < site::kKindCount; ++i) w.set_feels_mouse(site::kPictures + i, 0);
    for (int32_t i = 0; i < site::kKindCount; ++i) w.set_help(site::kKinds + i, 1, nullptr);
    site::hide_details(w);
    show_neighbours(w, site::kNeighbours);
}
void on_construct_building_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    using namespace site;
    Game& g = game();
    auto& state = town_view_state().site;
    const int32_t kind = id - kKinds;
    const bool is_kind = kind >= 0 && kind < kKindCount;
    if (!g.shown_building() && (is_kind || note == gui::Note::Answer)) return;  // it was forgotten while the page stayed; the original crashes
    switch (note) {
    case gui::Note::Button:
        if (id == kHelp) help(g, "st_bauen.txt", kTitle);
        else if (id == kCancel) tell_main_window(g, kBuildingCancelled);
        else if (is_kind) choose(g, kind);
        break;
    case gui::Note::Hover:
        if (!is_kind) break;
        state.shown = kind;
        show_details(g, w);
        break;
    case gui::Note::HoverLeave:
        if (!is_kind) break;
        state.shown = 0;
        hide_details(w);
        break;
    case gui::Note::Answer:
        if (id == kBuild) build(g);
        else if (id == kPeopleMoved) show_neighbours(w, kNeighbours);
        else if (id == kRewarded || id == kPunished) {      // other prices
            if (state.shown) show_kind(g, w, state.shown);
            else if (state.chosen) show_kind(g, w, state.chosen);
        }
        break;
    default: break;
    }
}

// ---- renting: all empty houses of a kind, by price --------------------------------------------------------------------------------------
namespace rent {
enum { kRestaurants = 1263, kWarehouses, kRestaurantSize = 1270, kPrice = 1273, kBefore = 1275, kNext, kRent = 1103, kWarehouseSize = 8001, kNeighbours = 8003,
    kText = 8013, kPicture = 8023 };
constexpr int32_t kTitle = 360, kTaken = 50;                // phrases

static bool is_warehouse(BuildingType t) { return t >= BuildingType::EmptyWarehouse && t <= BuildingType::EmptyWarehouse3; }
static int32_t price_of(Game& g, Building& b) {
    return town_view_state().rent.city->quote(b, is_warehouse(b.type()) ? Work::Warehouse : Work::Restaurant, g.own_player_company()).rent;
}
static void forget(Ptr<List>& l) {
    if (l) delete_list(l.get());
    l = nullptr;
}
static void sort_houses(Game& g) {
    auto& state = town_view_state().rent;
    if (state.by_price) host().release(state.by_price.get());
    state.by_price = nullptr;
    const int32_t count = state.all->live;
    if (count <= 0) return;
    state.by_price = static_cast<int32_t*>(host().allocate(uint32_t(count) * 4));
    for (int32_t i = 0; i < count; ++i) state.by_price[i] = i;
    original_sort(std::span(state.by_price.get(), size_t(count)), [&](int32_t a, int32_t b) {
        const int32_t first = price_of(g, *state.all->at<Building>(a)), second = price_of(g, *state.all->at<Building>(b));
        return first > second ? 1 : first < second ? -1 : 0;
    });
}
static void find_houses(bool warehouses) {
    auto& state = town_view_state().rent;
    if (state.all) delete_list(state.all.get());
    state.all = warehouses ? state.city->empty_warehouses() : state.city->empty_restaurants();
}
static int32_t count_and_delete(List* l) {
    const int32_t count = l->live;
    delete_list(l);
    return count;
}
static Building* house(int32_t position) {
    auto& state = town_view_state().rent;
    return state.all->at<Building>(state.by_price[position]);
}
static void show_house(Game& g, gui::Window& w) {
    auto& state = town_view_state().rent;
    if (!state.building) return;
    Building& b = *state.building;
    state.size = b.type() == BuildingType::EmptyRestaurant2 || b.type() == BuildingType::EmptyWarehouse2 ? 1 : b.type() == BuildingType::EmptyRestaurant3
        || b.type() == BuildingType::EmptyWarehouse3 ? 2 : 0;
    const char* const size = texts()[text_id::kFirstSize + state.size];
    w.set_text(kRestaurantSize, state.warehouses ? texts()[kBlank] : size);
    w.set_text(kWarehouseSize, state.warehouses ? size : texts()[kBlank]);
    show_phrase(w, kText, state.warehouses ? text_id::kWarehouseForRent : text_id::kHouseForRent);
    show_price(w, kPrice, state.city->quote(b, state.warehouses ? Work::Warehouse : Work::Restaurant, g.own_player_company()).rent);
    g.shown_building() = &b;
    b.show();
    show_building_picture(w, b.sprite(), BuildingPicture::Large, kPicture, -1, b);
}
static void show_cheapest(Game& g, gui::Window& w, bool warehouses) {
    auto& state = town_view_state().rent;
    find_houses(warehouses);
    if (state.all->live < 1) return w.press(warehouses ? kRestaurants : kWarehouses, true);
    state.warehouses = warehouses;
    sort_houses(g);
    state.building = house(0);
    show_house(g, w);
}
static void show_other(Game& g, gui::Window& w, int32_t step) {
    auto& state = town_view_state().rent;
    find_houses(state.warehouses);
    sort_houses(g);
    const int32_t count = state.all->live;
    if (count < 1) return;
    state.position += step;
    if (state.position < 0) state.position = count - 1;
    else if (state.position >= count) state.position = 0;
    state.building = house(state.position);
    show_house(g, w);
}
static void ask_for_contract(Game& g) {
    auto& state = town_view_state().rent;
    if (state.building->company() != City::kNobody) return refuse(g, kTitle, kTaken);
    Company& own = own_company(g);
    if ((state.warehouses ? own.warehouses() : own.restaurants()).live >= kMostPlaces)
        return refuse(g, kTitle, state.warehouses ? kTooManyWarehouses : kTooManyRestaurants);
    char text[256];
    state.price = price_of(g, *state.building);
    std::snprintf(text, sizeof text, texts()[text_id::kReallyLease], state.price);
    question(g, kRentBuilding, kTitle, text);
}
static void open_house(Game& g) {
    constexpr int32_t kRentRestaurant = 1;                  // step of the tutorial
    auto& state = town_view_state().rent;
    Building& b = *state.building;
    if (b.company() != City::kNobody) return refuse(g, kTitle, kTaken);
    Rivals& rivals = *g.rivals();
    if (!state.warehouses) {
        const int32_t id = rivals.open_restaurant(state.city->number(), b, g.user(), state.size, true);
        Restaurant& r = *own_company(g).restaurants().at<Restaurant>(id);
        r.bought() = 0;
        r.rent() = state.price;
        rivals.furnish(g.user(), r, {.style = Restaurant::kBare});
        if (Goals& t = tasks(g); !t.is_over() && t.tutorial_step() == kRentRestaurant) {
            ++t.tutorial_step();
            show_tutorial(g, false);
        }
        r.spend(int(Expense::Rent), float(state.price), false, kAll);
    } else {
        const int32_t id = rivals.open_warehouse(state.city->number(), b, g.own_player_company(), state.size, true);
        Warehouse& house = *own_company(g).warehouses().at<Warehouse>(id);
        house.is_built() = 0;
        house.rent() = state.price;
        house.pay_rent();
    }
    Missions& m = missions(g);
    use_up_first({&m.no_rent(), &m.half_rent(), &m.dear_rent()});
    tell_main_window(g, kBuildingRented, address_of(state.building.get()));
}
} // namespace rent
void fill_rent_building(gui::Window& w, bool opens) {
    using namespace rent;
    Game& g = game();
    auto& state = town_view_state().rent;
    state.city = &g.played_city();
    state.position = 0;
    town_view_ports().at_end(w, TownViewPorts::Page::RentBuilding);
    forget(state.all);
    if (opens) {
        one_down(w, {kRestaurants, kWarehouses});
        if (Building* const shown = g.shown_building().get())
            state.warehouses = shown->type() < BuildingType::EmptyRestaurant || shown->type() > BuildingType::EmptyRestaurant3;
        else state.warehouses = count_and_delete(state.city->empty_restaurants()) < 1;
    }
    w.press(kRestaurants + state.warehouses, true);
    find_houses(state.warehouses);
    const int32_t count = state.all->live;
    sort_houses(g);
    w.show(kRestaurants, count_and_delete(state.city->empty_restaurants()) > 0);
    w.show(kWarehouses, count_and_delete(state.city->empty_warehouses()) > 0);
    if (count > 0) {
        state.building = g.shown_building() ? g.shown_building() : Ptr<Building>(house(0));
        if (!state.building->for_rent()) state.building = house(0);
    // of an earlier game; the original reads its memory
    } else if (state.city->buildings().position_of(address_of(state.building.get())) < 0) state.building = nullptr;
    g.shown_building() = state.building;
    show_neighbours(w, kNeighbours);
    show_house(g, w);
}
void end_rent_building() {
    auto& state = town_view_state().rent;
    rent::forget(state.all);
    if (state.by_price) host().release(state.by_price.get());
    state.by_price = nullptr;
}
void on_rent_building_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    using namespace rent;
    Game& g = game();
    if (note == gui::Note::Button) switch (id) {
    case kHelp: help(g, "St_Filiale mieten.txt", kTitle); break;
    case kRent: ask_for_contract(g); break;
    case kRestaurants: show_cheapest(g, w, false); break;
    case kWarehouses: show_cheapest(g, w, true); break;
    case kBefore: show_other(g, w, -1); break;
    case kNext: show_other(g, w, 1); break;
    default: break;
    } else if (note == gui::Note::Answer) {
        if (id == kRentBuilding) open_house(g);
        else if (id == kPeopleMoved) show_neighbours(w, kNeighbours);
        else if (id == kPageLeft) {
            if (g.main_window()) tell_main_window(g, kPageLeft);
        } else if (id == kRestaurantsHaveChanged) {             // is there still a house to rent?
            City& town = g.played_city();
            if (!count_and_delete(town.empty_restaurants()) && !count_and_delete(town.empty_warehouses())) tell_main_window(g, kPageLeft);
        }
    }
}
} // namespace pc2::sim
