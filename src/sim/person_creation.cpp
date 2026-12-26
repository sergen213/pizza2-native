#include <algorithm>
#include <iterator>
#include "sim/building.h"
#include "sim/city.h"
#include "sim/employee.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/lock.h"
#include "sim/map.h"
#include "sim/map_ports.h"
#include "sim/person.h"
#include "sim/restaurant.h"

namespace pc2::sim {
namespace {


AnimationSet* figure_of(Role shown_as, bool in_restaurant, int32_t look) {
    SpriteLibrary& l = map_ports().library();
    switch (shown_as) {
    case Role::Angel: return l.angel().get();
    case Role::Devil: return l.devil().get();
    case Role::Graffiti: case Role::Graffiti2: return l.graffiti().get();
    case Role::StinkBomb: return l.stink_bomb().get();
    case Role::Explosion: return l.explosion().get();
    case Role::Bomb: return l.bomb().get();
    case Role::Resident: return l.figure_set(in_restaurant, 0, 0);
    default: return l.figure_set(in_restaurant, look, int32_t(shown_as));
    }
}
// Where somebody comes from when it is not from home.
BuildingType quarters(Role r) {
    switch (r) {
    case Role::Policeman: return BuildingType::Police;
    case Role::JobSeeker: case Role::Exterminator: return BuildingType::Administration;
    case Role::Punk: case Role::Guard: case Role::Gangster: case Role::Thug: case Role::Courier: return BuildingType::Jail;
    default: return BuildingType::Residence;
    }
}
} // namespace

void Person::create(Role r, int32_t city_id, int32_t new_look, Restaurant* in, Profession of_applicant) {
    orders().create(0);
    seen().create(0);
    vtable() = host().vtable(Class::Person);
    City& c = *game().city(city_id);
    role() = r;
    city() = city_id;
    look() = new_look;
    off_duty() = 1;
    sent_away() = hidden() = 0;
    employee() = hired_by() = id() = squad() = partner() = pause() = verdict() = time_zone() = -1;
    condition() = Condition::None;
    until_slot() = kNoSlot;
    facing() = goal() = target() = has_plan() = inside() = searching() = found() = counter() = 0;
    errand() = Errand::None;
    next_role() = Role(0);
    job() = Job::None;
    health() = 100;
    building() = assignment() = listed_in() = nullptr;
    expected_rating() = int32_t(random().in_range(30, 50));
    state() = State::Travelling;
    map() = in ? in->map() : c.map();
    guest_group() = int32_t(Role::Lout);
    create_figure(in != nullptr, r, in ? Profession::Any : of_applicant);
    set_bubble(Bubble::None);
    if (is_guest()) guest_group() = int32_t(r);
    if (is_special_guest()) guest_group() = int32_t(Role::BigShot);
    if (r == Role::Mayor) set_bubble(Bubble::Mayor);
    if (is_guest() || is_special_guest()) has_plan() = 1;

    home() = aim() = c.random_building(BuildingType::Residence, nullptr, false);
    pizzeria() = nullptr;
    destination() = nullptr;
    make_plan();
    time_zone() = -1;
    start_countdown(Countdown::UntilHungry);
    bubble() = Bubble::None;                    // the mayor's badge stays visible
    for (int32_t i = 0; i < kCompanies; ++i) visits(i) = last_rating(i) = opinion(i) = 0;
    // A town can lose its only building of a kind. The original crashes then; he lives in a residence instead, as those do who lose their home.
    if (const BuildingType q = quarters(r); q != BuildingType::Residence)
        if (Building* const b = c.random_building(q, nullptr, false)) home() = b;
    if (in) {
        building() = pizzeria() = in->building();
        inside() = 1;
        hidden() = 1;
    } else {
        place_at(map()->node(Graph::Footpaths, home()->door()));
        building() = home();
    }
    if (r == Role::Explosion) home() = building() = nullptr;
}
void Person::create(Reader& from) {
    orders().create(0);
    seen().create(0);
    vtable() = host().vtable(Class::Person);
    listed_in() = nullptr;
    load(from);
}
void Person::destroy() {
    vtable() = host().vtable(Class::Person);
    remove_figure();
    seen().destroy();
    orders().destroy();
}

void Person::create_figure(bool in_restaurant, Role shown_as, Profession of_applicant) {
    auto& f = *static_cast<Figure*>(host().allocate(Figure::kBytes));
    f.path().create();
    figure() = &f;
    if (shown_as == Role::ErrandBoy) look() = 0;                // there are no girls
    if (!map()) return;
    const bool is_guard = shown_as == Role::Policeman || shown_as == Role::Guard, is_gang = shown_as == Role::Gangster || shown_as == Role::Thug;
    if ((is_guard || is_gang) && is_dead()) {
        if (!inside()) return;
        shown_as = is_guard ? Role::Angel : Role::Devil;
    }
    const bool has_own_figure = shown_as == Role::Resident || (shown_as >= Role::Angel && shown_as <= Role::Bomb);
    if (role() == Role::JobSeeker && !has_own_figure) shown_as = Role(int32_t(Role::Applicant) + int8_t(of_applicant));
    AnimationSet* const set = figure_of(shown_as, in_restaurant, look());
    f.animations() = set;
    {
        const Locked lock(game().figures_lock());
        if (!set) { figure() = nullptr; return; }
        f.animation() = set->add(-1);
        f.person() = map_ports().library().signs()->add(-1);
    }
    f.bubble() = f.second_bubble() = 0xffff;
    f.next_on_cell() = f.next() = nullptr;
    f.path_position() = Figure::kNoPath;
    f.sequence() = -1;
    f.flags() = 0;
    f.node() = f.previous_node() = nullptr;
    for (int32_t* const none : {&f.cell(), &f.next_cell(), &f.awaited_cell(), &f.awaited_next_cell(), &f.waiting_side(), &f.claimed_cell(), &f.claimed_next_cell(),
                                &f.blocked_cell(), &f.blocked_next_cell(), &f.times_waited()}) *none = -1;
    set_gait(role() == Role::Waiter && in_restaurant ? kLoadedGait : 0);
    {
        const Locked lock(game().figures_lock());               // as in remove_figure()
        map()->add_figure(f);
    }
    if (in_restaurant) set->set_position(f.animation(), -1, -1);
    f.drawn() = {0xffff, 0xffff, -1, -1};
    f.field_74() = int32_t(address_of(this));
    f.car() = nullptr;
}

void Person::start_countdown(Countdown c) {
    constexpr int kGroups = 8;
    constexpr int32_t kHungry[kGroups] = {120, 150, 102, 90, 132, 162, 180, 60}, kSearch[kGroups] = {110, 120, 100, 80, 70, 130, 140, 90},
                      kPizza[kGroups] = {220, 240, 200, 160, 140, 260, 280, 180}, kPhone[kGroups] = {320, 340, 300, 260, 240, 360, 380, 280};
    const auto exactly = [&](int32_t steps) { countdown() = countdown_start() = steps; };
    const int32_t* steps = nullptr;
    switch (c) {
    case Countdown::UntilHungry: steps = kHungry; break;
    case Countdown::Search: case Countdown::ForWaiter: steps = kSearch; break;
    case Countdown::ForPizza: steps = kPizza; break;
    case Countdown::OnThePhone: steps = kPhone; break;
    case Countdown::GiveUp: case Countdown::PizzaIsComing: return exactly(5);
    case Countdown::Eat: return exactly(role() == Role::Celebrity || role() == Role::CelebrityGuest ? 80 : 30);
    default: return exactly(10);
    }
    int32_t usual = -1;                                         // people who never come as guests
    if (is_guest()) usual = steps[int32_t(role())];
    else if (is_special_guest() && !(role() == Role::CelebrityGuest && c == Countdown::UntilHungry)) usual = steps[int32_t(Role::BigShot)];
    exactly(usual + int32_t(random().in_range(0, 20)) - 10);
}
} // namespace pc2::sim
