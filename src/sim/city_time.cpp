// What happens in a town every hour and every day.
#include <algorithm>
#include "sim/branch_views.h"
#include "sim/city.h"
#include "sim/rivals.h"
#include "sim/city_titles.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/game.h"
#include "sim/game_people.h"
#include "sim/game_queries.h"
#include "sim/game_windows.h"
#include "sim/gui_menu.h"
#include "sim/host.h"
#include "sim/items.h"
#include "sim/lock.h"
#include "sim/map_ports.h"
#include "sim/names.h"
#include "sim/person.h"
#include "sim/player.h"
#include "sim/program.h"
#include "sim/restaurant.h"
#include "sim/sound.h"
#include "sim/texts.h"
#include "sim/visits.h"
#include "sim/window_events.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
constexpr int32_t kUsualApplicants = 10;    // of every profession
constexpr int32_t kSpace = 16;              // a phrase
constexpr int32_t kBuildingDone = 22;       // says the adviser
constexpr Profession kProfessions[] = {Profession::Cook, Profession::Manager, Profession::Waiter, Profession::ErrandBoy};

// What happens in the stadium: when it begins, and percent of each group of guests that would like to go.
constexpr int kEvents = 8;
struct StadiumEvent { int32_t hour, interest[kGuestGroups]; };
constexpr StadiumEvent kStadiumEvents[kEvents] = {
    {12, {0, 0, 0, 100, 0, 0, 0, 50}}, {15, {100, 50, 0, 0, 0, 0, 0, 0}}, {15, {0, 0, 0, 0, 100, 50, 0, 0}}, {9, {50, 100, 0, 0, 0, 0, 0, 0}},
    {15, {0, 0, 100, 0, 50, 0, 0, 0}}, {12, {0, 0, 0, 0, 0, 0, 50, 100}}, {12, {0, 0, 0, 50, 0, 0, 100, 0}}, {12, {0, 0, 50, 0, 0, 100, 0, 0}},
};
constexpr int32_t kEventLasts = 6;

struct Wanted { Role role; CityText title; int32_t for_each_company; };
constexpr Wanted kUnderworld[] = {{Role::Gangster, CityText::Gangster, 3}, {Role::Thug, CityText::Thug, 4}, {Role::Courier, CityText::Courier, 5}};
} // namespace

int32_t City::temperature() {
    const Clock& clock = game().clock();
    const int32_t* const noon = file().noon_temperature;
    constexpr int32_t kNoon = 12, kDrop = 6;
    if (clock.hour >= kNoon) return noon[clock.shown_quarter] + kDrop - (clock.hour - kNoon); // up to 12 degrees until midnight
    const int32_t midnight = noon[(clock.shown_quarter - 1) & 3] - kDrop;     // after the last day; a day is a quarter
    return (noon[clock.shown_quarter] - midnight + kDrop) * clock.hour / kNoon + midnight;
}

// --- Events in the stadium
void City::plan_event() {
    const int32_t last = event();
    do event() = random().next() & (kEvents - 1); while (event() == last);
    int32_t& hours = hours_to_event();
    constexpr int32_t kDay = 24;                                      // more than one day ahead, two at the most
    hours = kStadiumEvents[event()].hour - game().clock().hour + 2 * kDay;
    if (hours <= kDay) hours += kDay;
    if (hours > 2 * kDay) hours -= kDay;
}
const char* City::event_name() { return phrases::kEvents[event()]; }
int32_t City::event_interest(int32_t group) { return file().event_goers[group] * kStadiumEvents[event()].interest[group] / 100; }
void City::start_event() {
    int32_t percent[kGuestGroups];
    for (int i = 0; i < kGuestGroups; ++i) percent[i] = event_interest(i);
    for (Person* p : items<Person>(game().people()))
        if (!p->is_dead() && p->is_guest() && p->state() != State::WaitingForCourier && int32_t(random().in_range(1, 100)) <= percent[int(p->role())])
            invite_to_stadium(*p);
}

// --- People
Person* City::add_people(int32_t count, Role role, int32_t look) {
    Person* p = nullptr;
    for (; count > 0; --count) {
        p = &new_person(role, number(), look);
        program().names->full_name(look, p->name(), texts()[kSpace]);
        add_person(game(), *p);
    }
    return p;
}
void City::add_applicant(Employee* e) {
    auto* const a = static_cast<Applicant*>(host().allocate(sizeof(Applicant)));
    *a = {e, -1};
    applicants().add(a);
}
Applicant* City::applicant(int32_t position, int32_t* id) { return from_address<Applicant>(applicants().find(position, id)); }
void City::dismiss_applicant(Applicant* a) {
    Employee& e = *a->employee;
    remove_applicant(&e);
    forget_applicant(*a);
    host().release(a);
    e.leave_labour_market();
}
void City::balance_applicants() {
    for (const Profession p : kProfessions) {
        for (int32_t surplus = count_applicants(p) - kUsualApplicants; surplus > 0; --surplus) {
            Applicant* found = nullptr;
            for (Applicant* a : items<Applicant>(applicants())) if (a->employee->profession() == p) { found = a; break; }
            if (!found) break;
            dismiss_applicant(found);
        }
    }
    for (const Profession p : kProfessions)
        if (count_applicants(p) < kUsualApplicants && random().next() & 1) add_new_applicant(p);
}
void City::attract_underworld() {
    const int32_t companies = game().company_count();
    if (companies * 2 > count_unemployed(game(), Role::Guard)) add_people(1, Role::Guard, 0);
    for (int tries = 0; tries < 9; ++tries) { // one at most
        const Wanted& w = kUnderworld[random().in_range(0, 2)];
        if (companies * w.for_each_company <= count_unemployed(game(), w.role)) continue;
        Person& p = new_person(w.role, number());
        program().names->with_first_name(p.look(), p.name(), text(w.title));
        add_person(game(), p);
        return;
    }
}

// --- Building work
namespace {
// If the user looks at the page of this building site: another one takes its place.
void leave_page_of(Building& b) {
    constexpr int32_t kSizeButton = 1021;
    Game& g = game();
    if (g.page_state() != int32_t(Subject::BuildingSite) || !dialog_owner(g) || g.shown_building().get() != &b) return;
    close_page(g);
    g.shown_building() = nullptr;
    g.last_page_number(g.view()) = g.page_number(g.view());
    g.page_number(g.view()) = 1;
    window_ports().menu().show(int32_t(open_town_page(g, false)));
    gui::Window& buttons = *g.tabs();
    buttons.press(kSizeButton, false);
    buttons.lock(kSizeButton, false);
    buttons.show(kSizeButton, false);
}
} // namespace
void City::headquarters_finished(int32_t company) {
    ++headquarters_level()[company];
    game().company_or_none(company)->headquarters_level_since() = uint16_t(game().clock().days);
}
void City::finish_work(Building& house) {
    const int32_t owner = house.company();
    const bool own = owner == game().own_player_company();
    leave_page_of(house);
    if (own) window_ports().sound().play_statement(kBuildingDone);
    Restaurant* extended = nullptr;
    switch (house.next_type()) {
    case BuildingType::Restaurant: {
        Company& c = *game().company_or_none(owner);
        if (house.premises() == -1) {
            // open_restaurant() has changed the building already.
            Restaurant* const r = c.restaurants().at<Restaurant>(game().rivals()->open_restaurant(number(), house, c.player(), 0, true));
            if (!r) return;
            constexpr int32_t kUsualRent = 200;
            r->rent() = int32_t(double(file().prices) * kUsualRent);
            if (own) game().missions().check(Mission::BuildRestaurant);
            return;
        }
        if (own) game().missions().check(Mission::ExtendRestaurant);
        extended = c.restaurants().at<Restaurant>(house.premises());
        extended->finish_rebuilding();
        extended->check_all();
        if (extended->size() == 2 && extended->company() == game().own_player_company()) game().missions().check(Mission::LargestRestaurant);
        game().rivals()->enlarge_if_worthwhile(*extended, nullptr);
        break;
    }
    case BuildingType::Warehouse: {
        Company& c = *game().company_or_none(owner);
        if (house.premises() == -1) {
            c.warehouses().at<Warehouse>(game().rivals()->open_warehouse(number(), house, c.number(), 0, true))->is_built() = 1;
            if (own) game().missions().check(Mission::BuildWarehouse);
            break;
        }
        for (Warehouse* w : items<Warehouse>(c.warehouses()))
            if (w->building().get() == &house) { w->level() = (house.next_sprite() - building_sprite::kWarehouse) >> 2; break; }
        if (own) game().missions().check(Mission::ExtendWarehouse);
        break;
    }
    case BuildingType::Police:
        add_station(house);
        if (own) game().missions().check(Mission::BuildPoliceStation);
        break;
    case BuildingType::Headquarters: {
        game().company_or_none(owner)->headquarters() = &house;
        City& city = *game().city(game().current_city());
        if (own) game().missions().check(city.headquarters_level()[owner] ? Mission::ExtendHeadquarters : Mission::BuildHeadquarters);
        city.headquarters_finished(owner);
        if (own) tell_window(game().main_window(), kTabsChanged);
        break;
    }
    default:
        share_guests(game(), house);
    }
    house.change_to(house.next_type(), house.next_sprite());
    if (extended) extended->check_all();
    map()->changed() = 1;
}

// --- The clock
void City::work_hour(int32_t hour) {
    if (contest_hours() > 0 && --contest_hours() == 0) {
        finish_contest();
        tell_window(game().main_window(), kContestIsOver);
    }
    for (int32_t i = 0; i < kCompanies; ++i) {
        Company* const c = game().company_or_none(i);
        if (!c) continue;
        for (int32_t& consent : official_consent()[i]) consent = std::min(consent + 1, 100);
        police_attention()[i] = std::clamp(police_attention()[i] + std::max(0, game().player_of(*c).talent(Talent::Politician)), 0, 100);
    }
    if (hours_to_event() > 0) {
        if (--hours_to_event() == 0) {
            hours_to_event() = -kEventLasts;
            start_event();
        }
    } else if (++hours_to_event() == 0) {
        plan_event();
        for (Person* p : items<Person>(game().people())) if (!p->is_dead() && p->condition() == Condition::OnHoliday) end_of_match(*p);
    }
    for (Building* b : items<Building>(buildings())) if (b->hours_of_work() > 0 && --b->hours_of_work() == 0) finish_work(*b);
    send_mayor();
    --hours_to_change();
    --hours_to_fashion();
    if (hours_to_change() <= 0) {
        hours_to_change() = int32_t(random().in_range(kLeastHoursToChange, kMostHoursToChange));
        develop(kNobody, false);
        develop(best_sponsor(), true);
        develop(smallest_sponsor(), true);
        new_kind_taste(int32_t(random().in_range(0, kGuestGroups - 1)));
        new_trend(kNobody);
        move_guests();
    }
    if (hours_to_fashion() <= 0) {
        hours_to_fashion() = int32_t(random().in_range(kLeastHoursToFashion, kMostHoursToFashion));
        send_travelling(game(), kTravellers, kNobody, 0);
        change_fashion();
    }
    balance_applicants();
    if (hour % 3 == 0) attract_underworld();
}
void City::work_day(bool year_ends) {
    pay_police_donations();
    pay_mayor_donations();
    update_mayor_favour();
    send_official();
    if (year_ends) award_medals();
    for (int32_t i = applicants().count - 1; i >= 0; --i) {
        Applicant* const a = applicants().at<Applicant>(i);
        const int32_t age = a->employee->age();
        constexpr int32_t kOld = 60;
        if (age > kOld && ((random().next() & 7) == 0 || int32_t(random().in_range(0, 100)) < (age - kOld) * 20)) dismiss_applicant(a);
    }
    for (int i = 0; i < kSuppliers; ++i) {
        std::ranges::copy(suppliers()[i].delivered_today, suppliers()[i].delivered_yesterday);
        std::ranges::fill(suppliers()[i].delivered_today, 0);
    }
}

// The company's advertising flies over the city. It comes from one side and flies towards the middle of the other sides.
void City::start_plane(int32_t company) {
    Map& m = *map();
    AnimationSet& planes = *m.library()->planes();
    const int32_t plane = m.library()->company_planes()[company];
    AnimationSet::FrameBox picture = planes.frame_box(plane);
    planes.frame_corner(plane, picture.left, picture.top);
    const int32_t left = m.view_min_x(), top = m.view_min_y();
    const int32_t right = m.view_max_x() + map_ports().view_width(), bottom = m.view_max_y() + map_ports().view_height();
    int32_t x, y, direction;
    PlaneOrigin origin;
    const auto anywhere = [](int32_t from, int32_t to, bool& behind_middle) {
        const int32_t at = int32_t(random().in_range(from, uint32_t(to)));
        behind_middle = at > (to - from) / 2 + from;
        return at;
    };
    bool far;
    switch (random().in_range(0, 3)) {
    case 0:
        x = left - picture.width - picture.left;
        y = anywhere(top, bottom, far);
        origin = PlaneOrigin::Left;
        direction = far ? 4 : 2;
        break;
    case 1:
        x = right;
        y = anywhere(top, bottom, far);
        origin = PlaneOrigin::Right;
        direction = far ? 6 : 0;
        break;
    case 2:
        x = anywhere(left, right, far);
        y = top - picture.height - picture.top;
        origin = PlaneOrigin::Above;
        direction = far ? 0 : 2;
        break;
    default:
        x = anywhere(left, right, far);
        y = bottom;
        origin = PlaneOrigin::Below;
        direction = far ? 6 : 4;
    }
    map_ports().plane_origins()[company] = int32_t(origin);
    planes.set_position(plane, x, y);
    planes.start(plane, direction);
}
} // namespace pc2::sim
