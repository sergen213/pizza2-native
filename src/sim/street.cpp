// What people do outside restaurants, once a second.
#include "sim/duties.h"
#include "sim/company.h"
#include "sim/fights.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/meals.h"
#include "sim/people_internal.h"
#include "sim/visits.h"

namespace pc2::sim {
namespace {
bool has_arrived(Person& p) { return p.destination().get() == p.node(); }
Errand take_errand(Person& p) {
    const Errand e = p.errand();
    p.errand() = Errand::None;
    return e;
}
// A tourist takes the train, and somebody else comes to the city.
void change_places(Person& p) {
    Game& g = game();
    int group;
    do group = int(random().in_range(int(Role::Kid), uint32_t(Role::Tourist)));
    while (group == p.guest_group());
    const bool followed = g.shown_person().get() == &p;
    p.hidden() = true;
    p.set_state(State::Gone);
    Building& station = *g.played_city().random_building(BuildingType::TrainStation, nullptr, false);
    City& city = g.played_city();
    Person& next = *city.add_people(1, Role(group), int(random().in_range(0, 1)));
    next.appear_at(station, true);
    if (!followed) return;
    g.shown_person() = &next;
    g.person_was_chosen() = true;
}
} // namespace

void step_guest_outside(Person& p, int time_zone) {
    const bool moving = p.is_moving(), had_errand = p.errand() != Errand::None, searched = p.searching(), had_found = p.found();
    guest_outside(p, time_zone);
    if (moving) {
        if (searched) p.look_for_pizzeria();
        else p.check_plan(time_zone);
        return;
    }
    if (had_errand && has_arrived(p)) {
        switch (take_errand(p)) {
        case Errand::Visit:
            if (p.building() && p.is_special_guest()) p.enter_restaurant();
            return;
        case Errand::LeaveCity: return change_places(p);
        case Errand::Holiday: return arrive_at_stadium(p);
        default: return;
        }
    }
    if (had_found && p.building() && p.building()->type() == BuildingType::Restaurant) return p.enter_restaurant();
    switch (p.state()) {
    case State::Strolling: return p.stroll();
    case State::Travelling:
        if (!p.aim() || p.aim()->type() == BuildingType::BuildingSite) return;
        p.hide_in(p.aim().get());
        return p.wait_or_leave();
    case State::Walking:
        if (!p.check_plan(time_zone)) p.walk_to_aim();
        return;
    case State::AtBuilding:
        if (p.listed_in()) p.check_plan(time_zone);
        else p.follow_plan();
        return;
    case State::LeavingBuilding:
        p.come_out_of(p.building().get());
        return p.set_state(State::Walking);
    default: return;
    }
}

namespace {
// The cloud of an explosion; home() is the building. In its middle the building disappears behind it.
void explosion(Person& p) {
    Game& g = game();
    constexpr int kDuration = 6, kMiddle = 4;
    if (p.counter() > 0) --p.counter();
    if (p.is(State::Arrived)) {
        if (p.counter()) return;
        p.start_motion(0);
        window_ports().sound().play_once_more(int32_t(CitySound::Explosion));
        p.counter() = kDuration;
        return p.set_state(State::Bursting);
    }
    if (!p.is(State::Bursting)) return;
    if (p.counter() == kMiddle) {
        Building& b = p.need_home();
        const auto ruin = [&] {
            g.played_city().start_work(b, Work::Demolition, -1, BuildingType::Ruin, -1);
            b.for_sale() = true;
            b.for_rent() = false;
        };
        switch (Blast(p.target())) {
        case Blast::Ruin: ruin(); break;
        case Blast::Headquarters:
            g.company_or_none(b.company())->go_bankrupt(true);
            tell_window(game().page(), kShowFirstPage2);
            break;
        case Blast::Warehouse:
            if (Warehouse* const w = g.warehouse(b.company(), b.premises())) game().remove_warehouse(*w);
            ruin();
            tell_window(game().page(), kWarehouseIsGone);
            break;
        default: break;
        }
        if (p.target() >= int(Blast::Ruin) && p.target() <= int(Blast::Warehouse)) b.station() = -1;
        b.destroyed() = false;
    }
    if (p.counter() > 0) return;
    p.set_state(State::Gone);
    g.people_left() = true;
    p.hidden() = true;
}
bool counts_to_zero(Person& p) { return --p.counter() == 0; }
void set_off(Person& p, Errand e) {
    p.go_to(*p.assignment(), e);
    p.counter() = -1;
}
} // namespace

void step_outside(Person& p) {
    const bool moving = p.is_moving(), had_errand = p.errand() != Errand::None, changes = p.next_role() != Person::kSameRole;
    if (p.is(Role::Explosion)) return explosion(p);
    if (moving) {
        if (!p.is(Role::FlyerBoy)) return;
        if (p.is(State::GoingToWork)) p.goal() = p.motion();
        else if (p.is(State::Pausing) && counts_to_zero(p)) {
            p.stop_motion();
            p.walk_about();
            p.set_state(State::GoingToWork);
        }
        return;
    }
    switch (p.role()) {
    case Role::Supplier:
        if (p.is(State::Unloading) && counts_to_zero(p)) set_off(p, Errand::Warehouse);
        break;
    case Role::Policeman:
        if (p.is(State::Arrived)) {
            if (counts_to_zero(p)) set_off(p, Errand::JoinRaid);
        } else if (p.is(State::DefenceOutside)) fight_outside(p);
        break;
    case Role::Guard: case Role::Gangster:
        if (p.is(State::AmbushOutside) || p.is(State::DefenceOutside)) fight_outside(p);
        break;
    case Role::Thug:
        if (p.is(State::DefenceOutside)) fight_outside(p);
        break;
    case Role::FlyerBoy: // hands out a leaflet
        if (!p.is(State::GoingToWork)) break;
        p.counter() = 3;
        p.set_state(State::Pausing);
        return p.start_motion(p.goal() + motion::kFlyerBoyGivesLeaflet);
    default: break;
    }
    if (changes) return change_role(p);
    if (had_errand && has_arrived(p)) return do_errand(p, take_errand(p));
    switch (p.state()) {
    case State::Travelling:
        p.hide_in(p.building().get());
        return p.wait_or_leave();
    case State::Walking: return p.walk_to_aim();
    case State::LeavingBuilding:
        p.come_out_of(p.building().get());
        return p.set_state(State::Walking);
    default: return;
    }
}
} // namespace pc2::sim
