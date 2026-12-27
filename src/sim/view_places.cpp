// Pages about buildings: restaurants, building sites, the stadium and houses where guests go.
#include <algorithm>
#include <cstdio>
#include "sim/branch_views.h"
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/game_people.h"
#include "sim/game_queries.h"
#include "sim/game_windows.h"
#include "sim/gui_menu.h"
#include "sim/local_list.h"
#include "sim/new_list.h"
#include "sim/object_windows.h"
#include "sim/restaurant.h"
#include "sim/rounding.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"
#include "sim/warehouse.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
constexpr int32_t kHelp = 8000;
constexpr int32_t kHoursOfDay = 24, kQuarters = 4;
struct Date { int32_t hour, quarter, year; };               // quarter 0..3
Date date_in(int32_t hours) {
    const Clock& now = game().clock();
    Date d{now.hour + hours, now.shown_quarter, now.year};
    while (d.hour > kHoursOfDay) {                          // a played day is a quarter of the year
        d.hour -= kHoursOfDay;
        if (++d.quarter < kQuarters) continue;
        d.quarter = 0;
        ++d.year;
    }
    return d;
}
} // namespace

// ---- a restaurant of a competitor, on the map -----------------------------------------------------------------------------------------
void show_rival_branch(gui::Window& w) { show_rival_information(w, true); }
void on_rival_branch_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    enum { kLostGuests = 1184, kVisit = 8001 };
    Building* const b = game().shown_building().get();
    if (note == gui::Note::Button) {
        if (id == kHelp) help("In_fremde filiale.txt", text_id::kBuilding);
        else if (id == kVisit) game().main_window()->notify(kVisitRival, gui::Note::Answer, address_of(restaurant_in(*b)));
    } else if (note == gui::Note::Answer && id == kPeopleHaveMoved && b) {
        Company* const c = game().company_or_none(b->company());
        if (!c) return;
        if (Restaurant* const r = restaurant_in(*b)) show_guests(w, kLostGuests, c->number(), r);
    }
}

// ---- a restaurant of the user --------------------------------------------------------------------------------------------------------------
namespace {
enum { kBranchName = 8001, kBranchBefore = 8003, kChooseOther, kBranchAfter, kVisitItsWarehouse, kLostGuestsOfBranch = 8009, kLines = 8022,
    kUseOfCapacity = 8026, kBranchHelp = 8035, kWarehouseName };
constexpr int32_t kLineCount = 4;
void show_use_of_capacity(gui::Window& w) {
    const ObjectWindows& state = object_windows();
    draw_capacity(w, kUseOfCapacity, *state.branch_font, state.branch.get(), object_window_ports().branch_lines());
}
void go_to_branch(gui::Window& w, Restaurant& r) {
    Building& b = *r.building();
    game().shown_building() = &b;
    b.show();
    show_branch(w);
}
void drop_branch_font() {
    Ptr<gui::Font>& font = object_windows().branch_font;
    if (font) window_ports().menu().release_font(font.get());
}
} // namespace
void end_branch() {
    drop_branch_font();
    object_windows().branch_font = nullptr;
}
void show_branch(gui::Window& w) {
    constexpr int32_t kLeftKey = 305, kRightKey = 307, kFaces = 1470;
    ObjectWindows& state = object_windows();
    w.end_function = object_window_ports().function(ObjectWindowPorts::End::Branch);
    w.end_argument = 0;
    w.add_hotkey(kBranchBefore, kLeftKey);
    w.add_hotkey(kBranchAfter, kRightKey);
    drop_branch_font();
    state.branch_font = window_ports().menu().load_font("VERDANA7.fnt");
    Building& b = *game().shown_building();
    Company& c = *game().company_or_none(b.company());
    state.branch = c.restaurants().at<Restaurant>(b.premises());
    Restaurant& r = *state.branch;
    state.branch_id = r.number();
    set_text_of_button(w, kChooseOther, text_id::kChangeRestaurant);
    w.set_text(kBranchName, r.name());
    if (Warehouse* const house = c.warehouse_for(&r)) {
        w.show(kVisitItsWarehouse, true);
        print(w, kWarehouseName, "%s %s", texts()[text_id::kWarehouseOf], house->name());
    } else {
        w.hide_now(kVisitItsWarehouse);
        w.set_text(kWarehouseName, texts()[text_id::kNoWarehouseAssigned]);
    }
    show_use_of_capacity(w);
    show_guests(w, kLostGuestsOfBranch, game().own_player_company(), &r);
    for (int32_t i = 0; i < kLineCount; ++i) w.press(kLines + i, object_window_ports().branch_lines()[i] == 1);
    show_ratings(w, kFaces, texts()[text_id::kRestaurantRating], [&](int32_t group) { return r.rating(group, true); });
}
void on_branch_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    Game& g = game();
    ObjectWindows& state = object_windows();
    if (note == gui::Note::Answer) {
        if (id == kChooseBranch) {
            // none: it was closed while the user chose
            Company* const owner = g.shown_building() ? g.company_or_none(g.shown_building()->company()) : nullptr;
            if (Restaurant* const r = owner ? owner->restaurants().at<Restaurant>(g.dialog_value()) : nullptr) go_to_branch(w, *r);
        } else if (id == kPeopleHaveMoved) show_guests(w, kLostGuestsOfBranch, g.own_player_company(), state.branch.get());
        return;
    }
    if (note != gui::Note::Button) return;
    if (id == kBranchHelp) return help("In_filiale.txt", text_id::kRestaurant);
    if (id >= kLines && id < kLines + kLineCount) {
        object_window_ports().branch_lines()[id - kLines] = int32_t(value);
        return show_use_of_capacity(w);
    }
    if (id < kBranchBefore || id > kVisitItsWarehouse) return;
    Company* const owner = g.shown_building() ? g.company_or_none(g.shown_building()->company()) : nullptr;
    if (!owner) return;                                     // the restaurant was given up while its page is open; the original crashes
    Company& c = *owner;
    const List& all = c.restaurants();
    switch (id) {
    case kBranchBefore:
    case kBranchAfter:
        if (all.count < 2) return;
        state.branch_id = id == kBranchBefore ? restaurant_before(g, state.branch_id, true) : restaurant_after(g, state.branch_id, true);
        go_to_branch(w, *all.at<Restaurant>(state.branch_id));
        break;
    case kChooseOther: {
        if (!all.count) return;
        List* const lines = new_list();
        for (int32_t i = 0; i < all.count; ++i) add_line(*lines, all.at<Restaurant>(i)->name(), uint32_t(all.at<Restaurant>(i)->number()));
        choose_from_list(g, kChooseBranch, texts()[text_id::kChooseRestaurant], texts()[text_id::kSpace], lines, state.branch->number(), nullptr);
        break;
    }
    default:
        if (Warehouse* const house = c.warehouse_for(state.branch.get()))
            g.main_window()->notify(kVisitWarehouse, gui::Note::Answer, address_of(house->building().get()));
        break;
    }
}

// ---- a building where guests live, work or enjoy themselves --------------------------------------------------------------------------------
namespace {
constexpr int32_t kBuildingNames = 592;
constexpr int32_t kRoles = 36;
using PlansByZone = int32_t[Person::kTimeZones][kGuestGroups];
void show_visitors(gui::Window& w) {
    enum { kPeople = 1065, kPlans = 8005 };
    Building* b = game().shown_building().get();
    if (b->type() == BuildingType::SpecialBuilding) b = played_city().random_building(BuildingType::SpecialBuilding, nullptr, false);
    int32_t people[kRoles];
    PlansByZone plans = {};
    for (int32_t role = 0; role < kRoles; ++role) people[role] = b->count_visitors(Role(role));
    show_crowd(w, kPeople, people);
    count_planned_visits(game(), *b, plans);
    show_visits_by_hour(w, kPlans, plans);
}
// How many percent of a group want to be in such a building, at the best time of the day.
void most_interested(BuildingType type, int32_t (&percent)[kGuestGroups]) {
    int32_t wishes[kGuestGroups][Person::kTimeZones] = {}, members[kGuestGroups] = {};
    Game& g = game();
    for (int32_t i = 0; i < g.people().count; ++i) {
        Person& p = *g.person(i);
        if (!p.is_guest()) continue;
        const auto group = size_t(p.role());
        ++members[group];
        for (int32_t zone = 0; zone < Person::kTimeZones; ++zone) wishes[group][zone] += p.plan(zone)->type() == type;
    }
    for (int32_t group = 0; group < kGuestGroups; ++group) {
        percent[group] = 0;
        for (const int32_t n : wishes[group]) percent[group] = std::max(percent[group], (members[group] / 2 + n * 100) / members[group]);
    }
}
} // namespace
void show_public_building(gui::Window& w) {
    enum { kName = 1083, kPrice = 8002, kBuild, kPicture = 8012, kFaces = 8148 };
    Building& b = *game().shown_building();
    w.set_text(kName, texts()[kBuildingNames + int32_t(b.type())]);
    if (!b.can_be_bought()) show_visible(w, {kPrice, kBuild}, false);
    show_building_picture(w, b.sprite(), BuildingPicture::Large, kPicture, -1, b);
    show_visitors(w);
    int32_t percent[kGuestGroups];
    most_interested(b.type(), percent);
    show_ratings(w, kFaces, texts()[text_id::kMaximum], [&](int32_t group) { return percent[group]; });
}
void on_public_building_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    constexpr int32_t kBuild = 8003;
    if (note == gui::Note::Button) {
        Building* const b = game().shown_building().get();
        if (id == kHelp && b) help("In_Geb\xe4ude.txt", kBuildingNames + int32_t(b->type()));     // none: the original crashes
        else if (id == kBuild) game().main_window()->notify(kBuildHere, gui::Note::Answer);
    } else if (note == gui::Note::Answer && id == kPeopleHaveMoved && game().shown_building()) show_visitors(w);
}

// ---- a building site ---------------------------------------------------------------------------------------------------------------------------
namespace {
enum { kHoursLeft = 1048, kPlaceOnMap = 8002 };
constexpr int32_t kHours = 55;                              // phrase: "h"
void show_hours_left(gui::Window& w) { print(w, kHoursLeft, "%d %s", object_windows().site->hours_of_work(), texts()[kHours]); }
// What an extension of a restaurant or warehouse costs, or else the price of the building.
int32_t cost_of_work(Building& b) {
    const bool is_restaurant = b.next_type() == BuildingType::Restaurant;
    if (!is_restaurant && b.next_type() != BuildingType::Warehouse) return b.price();
    // Of a warehouse the size is counted from the picture of the building site, not from that of the finished house.
    const int32_t size = (b.next_sprite() - (is_restaurant ? building_sprite::kRestaurant : building_sprite::kWarehouse)) >> 2;
    if (size != 1 && size != 2) return b.price();
    const float step = is_restaurant ? (size == 1 ? 2000.0f : 3000.0f) : (size == 1 ? 1000.0f : 2000.0f);
    return truncate(double(played_city().price_level()) * step);
}
} // namespace
void show_building_site(gui::Window& w) {
    enum { kPriceText = 1039, kPrice = 1049, kReady, kOwner, kPicture = 8020, kWhat };
    ObjectWindows& state = object_windows();
    state.site = game().shown_building();
    Building& place = *state.site;
    Company* const owner = place.company() == -1 || place.type() == BuildingType::Police ? nullptr : game().company_or_none(place.company());
    int32_t colour = owner ? owner->colour_index() + 1 : -1, sprite = place.next_sprite();
    enum { kRestaurantName = 406, kWarehouseName = 608, kPoliceName, kNoName = 16 };     // phrases
    char what[0x80];
    const auto name = [&](int32_t phrase) { std::snprintf(what, sizeof what, "%s", texts()[phrase]); };
    switch (place.next_type()) {
    case BuildingType::Restaurant:
        sprite = place.sprite_from(building_sprite::kRestaurant);
        name(kRestaurantName);
        break;
    case BuildingType::Warehouse: {
        Warehouse* const house = game().company_or_none(place.company())->warehouse_in(&place); // one that grows, or a new one
        sprite = place.sprite_from(building_sprite::of_size(building_sprite::kWarehouse, house ? house->level() + 1 : 0));
        name(kWarehouseName);
        break;
    }
    case BuildingType::Police:
        colour = -1;
        name(kPoliceName);
        break;
    case BuildingType::Headquarters:
        std::snprintf(what, sizeof what, "%s %s%d", texts()[text_id::kHeadquartersBuilding], texts()[text_id::kLevel], owner->level() + 1);
        break;
    default: name(kNoName); break;
    }
    w.set_text(kWhat, what);
    show_building_picture(w, sprite, BuildingPicture::Large, kPicture, colour, place);
    constexpr int32_t kMayor = 164;
    w.set_text(kOwner, owner ? owner->name() : texts()[kMayor]);
    show_hours_left(w);
    const Date ready = date_in(place.hours_of_work());
    print(w, kReady, "%d/%d", ready.quarter + 1, ready.year);
    if (owner) show_money(w, kPrice, cost_of_work(place));
    else show_visible(w, {kPrice, kPriceText}, false);
    show_neighbours(w, kPlaceOnMap);
}
void on_building_site_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    if (note == gui::Note::Button && id == kHelp) help("In_Im Bau.txt", text_id::kBuildingSite);
    else if (note == gui::Note::Answer) {
        if (id == kHourHasPassed) show_hours_left(w);
        else if (id == kPeopleHaveMoved) show_neighbours(w, kPlaceOnMap);
    }
}

// ---- the stadium ---------------------------------------------------------------------------------------------------------------------------------
static void show_stadium_state(gui::Window& w) {
    enum { kWhen = 8004, kDate, kAt, kHour, kSpectators = 8010, kEvent = 8022 };
    LocalList spectators;                                   // nobody reads it
    City& city = played_city();
    w.set_text(kEvent, city.event_name());
    if (city.hours_to_event() > 0) {
        const Date begins = date_in(city.hours_to_event());
        show_visible(w, {kWhen, kAt, kHour}, true);
        print(w, kDate, "%d.Quarter %d", begins.quarter + 1, begins.year);
        print(w, kHour, "%02d.00", begins.hour);
        return;
    }
    show_visible(w, {kWhen, kAt, kHour}, false);
    w.set_text(kDate, texts()[text_id::kEventTakesPlace]);
    int32_t counts[kGuestGroups] = {};
    Game& g = game();
    for (int32_t i = 0; i < g.people().count; ++i) {
        Person& p = *g.person(i);
        if (p.condition() != Condition::OnHoliday) continue;
        spectators.add(&p);
        if (p.is_guest()) ++counts[size_t(p.role())];
    }
    show_guests(w, kSpectators, counts);
}
void show_stadium(gui::Window& w) {
    enum { kFaces = 1422, kPicture = 8021 };
    show_ratings(w, kFaces, texts()[text_id::kChanceOfVisit], [](int32_t group) { return played_city().event_interest(group); });
    Building& b = *game().shown_building();
    show_building_picture(w, b.sprite(), BuildingPicture::Large, kPicture, -1, b);
    show_stadium_state(w);
}
void on_stadium_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    constexpr int32_t kStadiumHelp = 8012;
    if (note == gui::Note::Button && id == kStadiumHelp) help("In_Stadion.txt", text_id::kStadium);
    else if (note == gui::Note::Answer && id == kHourHasPassed) show_stadium_state(w);
}
} // namespace pc2::sim
