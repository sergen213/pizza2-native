// The people in a restaurant, and its orders.
#include <cstdlib>
#include <cstring>
#include "sim/game_people.h"
#include "sim/restaurant_internal.h"

namespace pc2::sim {
namespace {
constexpr int kMostVermin = 30;
} // namespace

Person* Restaurant::person(int i) { return game().people().at<Person>(int32_t(building()->visitors().find(i))); }

namespace {
template <class Fits> int count(Restaurant& r, Fits fits) {
    int found = 0;
    for (int i = 0; i < r.building()->visitors().count; ++i) found += bool(fits(*r.person(i)));
    return found;
}
} // namespace
Person* Restaurant::cleaner() {
    for (int i = 0; i < building()->visitors().count; ++i) if (Person* const p = person(i); p->role() == Role::Cleaner) return p;
    return nullptr;
}
int Restaurant::count_guards() { return building()->count_visitors(Role::Guard); }
int Restaurant::count_police() { return building()->count_visitors(Role::Policeman); }
int Restaurant::count_waiting_gangsters() {
    return count(*this, [](Person& p) { return p.role() == Role::Gangster && p.job() == Job::DemandProtectionMoney; });
}
int Restaurant::count_attackers() {
    return count(*this, [](Person& p) {
        return p.role() == Role::Thug || (p.role() == Role::Gangster && p.job() != Job::Abduct && p.job() != Job::DemandProtectionMoney
            && p.job() != Job::CollectProtectionMoney);
    });
}
int Restaurant::count_suspects(Job raid) {
    return count(*this, [raid](Person& p) {
        const bool fighter = p.is(Role::Gangster) || p.is(Role::Thug);
        const bool suspect = raid == Job::RaidGangsters ? fighter : (raid == Job::RaidAll || raid == Job::RaidStockroom)
            && (fighter || p.is(Role::Courier) || p.is(Role::Punk));
        return suspect && !p.is(State::Surrendered) && !p.is(State::LedAway) && p.condition() != Condition::Arrested && p.job() != Job::DemandProtectionMoney
            && p.job() != Job::CollectProtectionMoney;
    });
}
int Restaurant::count_vermin() {
    if (!building()) return 0;
    int all = 0;
    for (const Role kind : {Role::Woodworm, Role::Cockroach, Role::Rat}) all += building()->count_visitors(kind);
    return all;
}
int Restaurant::count_guests() { return building() ? count(*this, [](Person& p) { return p.has_plan() != 0; }) : 0; }

// For the waiter: the nearest guest who sits at a table. Guests who are on another map by now leave the list.
Person* Restaurant::nearest_waiting_guest(Person& waiter) {
    if (!building()) return nullptr;
    Node* const here = waiter.node();
    Person* nearest = nullptr;
    int shortest = 0;
    for (int i = building()->visitors().count - 1; i >= 0; --i) {
        Person* const p = person(i);
        if (p->state() != State::WaitingForWaiter) continue;
        if (p->map() != waiter.map()) { building()->strike_off(*p); continue; }
        const int dx = here->x - p->node()->x, dy = here->y - p->node()->y, distance = dx * dx + dy * dy;
        if (!nearest || distance < shortest) { nearest = p; shortest = distance; }
    }
    return nearest;
}
Person* Restaurant::nearest_vermin(Person& hunter) {
    const auto position = [this](Person& p, int& x, int& y) {
        if (Figure* const f = p.figure().get()) f->animations()->any_position(f->animation(), x, y);
        x += map()->feet_x();
        y += map()->feet_y();
    };
    constexpr int kFartherThanAny = 90'000'000;
    int x = 0, y = 0, shortest = kFartherThanAny;
    position(hunter, x, y);
    Person* nearest = nullptr;
    int px = 0, py = 0;
    for (int i = 0; i < building()->visitors().count; ++i) {
        Person& p = *person(i);
        if (!p.is_vermin() || !p.figure() || p.state() == State::DeadVermin) continue;
        position(p, px, py);
        if (const int distance = std::abs(x - px) * 3 + std::abs(y - py) * 4; distance < shortest) { shortest = distance; nearest = &p; }
    }
    return nearest;
}

void Restaurant::add_order(Person& guest) { orders().add(uint32_t(guest.id())); }
void Restaurant::add_meal(Person& guest) { meals().add(uint32_t(guest.id())); }
void Restaurant::add_delivery(Person& guest) { deliveries().add(uint32_t(guest.id())); }
bool Restaurant::is_seat_taken(Furniture& chair, Person* except) {
    for (int i = 0; i < building()->visitors().count; ++i) if (Person* const p = person(i); p != except && p->target() == chair.tile()) return true;
    return false;
}

void Restaurant::expel(Person* p) {
    building()->leave(*p, false);
    remove_person(game(), *p);
}
void Restaurant::expel_intruders() {
    if (!building()) return;
    for (int i = 0; i < building()->visitors().count;) {
        Person* const p = person(i);
        switch (p->role()) {
        case Role::Rat: case Role::Cockroach: case Role::Woodworm: case Role::Graffiti: case Role::Graffiti2: case Role::StinkBomb: case Role::Bomb:
            expel(p);
            i = 0;
            break;
        default: ++i;
        }
    }
}
// A punk who still waits for the bang goes.
bool Restaurant::remove_graffiti() {
    bool any = false;
    {
        const Locked lock(game().figures_lock());
        if (!building()) return false;
        for (int i = building()->visitors().count - 1; i >= 0; --i) {
            Person* const p = person(i);
            if (p->role() != Role::Graffiti && p->role() != Role::Graffiti2) continue;
            if (Person* const victim = game().people().at<Person>(p->partner()); victim && victim->inside() && victim->pizzeria() == building()) {
                if (victim->is_walking()) victim->stop_walking();
                else victim->stop_motion();
                victim->set_state(State::GoingToExit);
                victim->set_job(Job::None);
            }
            expel(p);
            any = true;
        }
    }
    if (any) room_rated() = 0;
    return any;
}

void Restaurant::breed_vermin() {
    if (is_locked() || closed() || building()->count_visitors(Role::Cockroach) >= kMostVermin) return;
    List parents;
    parents.create(0);
    for (int i = 0; i < building()->visitors().count; ++i) if (Person* const p = person(i); p->role() == Role::Cockroach && p->state() != State::DeadVermin)
        parents.add(p);
    if (parents.count > 0) {
        Person* const parent = parents.at<Person>(int(random().in_range(0, uint32_t(parents.count - 1))));
        Person& young = *game().city(game().current_city())->send_to(*this, Role::Cockroach);
        young.place_at(parent->node());
        young.set_state(State::Arrived);
        if (building() && building()->count_visitors(Role::Exterminator) > 0) young.show_health();
    }
    parents.destroy();
}
void Restaurant::switch_off(int yes) {
    if (yes != 1) return;
    dark() = 1;
    for (int i = 0; i < building()->visitors().count; ++i) if (Person& p = *person(i); p.is_vermin()) p.show_health();
}
void Restaurant::switch_on(int yes) {
    if (yes != 1) return;
    dark() = 0;
    for (int i = 0; i < building()->visitors().count; ++i) if (Person& p = *person(i); p.is_vermin() && p.figure()) p.clear_bubble_picture();
}

namespace {
void leave_table(Restaurant& r, Person& p) {
    if (p.bubble() == Bubble::Empty) if (Cell* const t = clear_plate(p)) r.map()->redraw_table(*t);
}
} // namespace
// Everybody runs away who is a guest or works here.
void Restaurant::frighten_guests(Bubble bubble) {
    const int count = building()->visitors().count;
    if (is_users(*this)) raise(Alarm::Fright, *building());
    bool any = false;
    for (int i = 0; i < count; ++i) {
        Person& p = *person(i);
        if (p.is_dead() || !p.inside() || p.sent_away()) continue;
        switch (p.role()) {
        case Role::Gangster: case Role::Thug: case Role::Courier: case Role::Guard: case Role::Punk: case Role::Policeman:
        case Role::Graffiti: case Role::Graffiti2: case Role::StinkBomb: case Role::Bomb: case Role::Rat: case Role::Cockroach: case Role::Woodworm: continue;
        default: break;
        }
        p.sent_away() = 1;
        leave_table(*this, p);
        p.set_bubble(bubble);
        rate_restaurant(p, *this, 0);
        any = true;
        p.last_rating(company()) = 0;
    }
    if (!any) return;
    constexpr int kScreams = 0x25;
    window_ports().sound().play_in_restaurant(this, kScreams);
    game().rivals()->change_anger_of(company(), 1);
}
// The chair breaks under a guest.
void Restaurant::lose_chair(Furniture& chair) {
    constexpr int kWithoutChair = 20;                       // his rating
    for (int i = 0; i < building()->visitors().count; ++i) {
        Person& p = *person(i);
        if (p.role() < Role(0) || p.role() > Role::Tourist || p.goal() != chair.tile()) continue;
        leave_table(*this, p);
        p.sent_away() = 1;
        p.set_bubble(Bubble::Disgusted);
        p.start_countdown(Countdown(7));
        rate_restaurant(p, *this, 0);
        p.last_rating(company()) = kWithoutChair;
    }
}

bool Restaurant::is_locked() { return !building() || building()->destroyed(); }
void Restaurant::set_locked(int locked) { building()->destroyed() = locked; }
bool Restaurant::set_pending_change(int change) {
    if (change == NoChange) { pending_change() = NoChange; return true; }
    if (change < pending_change()) return false;
    if (change > pending_change()) {
        pending_change() = change;
        set_locked(1);
    }
    return true;
}
bool Restaurant::request_change(int change) {
    if (!set_pending_change(change)) return false;
    const int count = building()->visitors().count;
    for (int i = 0; i < count; ++i) person(i)->sent_away() = 1;
    return true;
}
void Restaurant::furnish_as(int style, int floor, int walls, int money) {
    furnish_style() = style;
    furnish_money() = money;
    furnish_floor() = floor;
    furnish_walls() = walls;
    request_change(FurnishAs);
}
// Returns 1 while the house stays closed for another reason.
int Restaurant::wait_for_empty_room() {
    if (pending_change() == NoChange) return 0;
    const int count = building()->visitors().count;
    int i = count - 1;
    for (; i >= 0; --i) {
        Person& p = *person(i);
        if (!p.inside()) building()->leave(p, false); // left over by mistake
        else if (!((p.role() >= Role::Graffiti && p.role() <= Role::Bomb) || p.is_vermin())) break;
    }
    if (i >= 0) {
        for (int k = 0; k < count; ++k) person(k)->sent_away() = 1;
        return 0;
    }
    if (pending_change() == Hold) return 1;
    if (pending_change() == BlowUp) {
        game().city(game().current_city())->start_explosion(1, *building());
        return 1;
    }
    do_pending_change();
    return 0;
}
void Restaurant::do_pending_change() {
    const int change = pending_change();
    const auto furnish = [this](int style, int floor, int walls, int money) {
        game().rivals()->stop_thinking();
        clear_room(0);
        game().rivals()->furnish(company_of(*this).player(), *this, {style, floor, walls, money});
        game().rivals()->go_on_thinking();
    };
    set_pending_change(NoChange);
    switch (change) {
    case Clear: clear_room(0); break;
    case FurnishBySize: game().rivals()->add_ovens(*this, 1); break;
    case Furnish: furnish(-1, -1, -1, -1); break;
    case FurnishAs: furnish(furnish_style(), furnish_floor(), furnish_walls(), furnish_money()); break;
    case Enlarge: enlarge(); break;
    }
    set_locked(0);
    if (game().shown_restaurant().get() != this) return;
    tell_window(game().tabs(), kRestaurantTabsHaveChanged);
    tell_window(game().page(), kExtensionBegins);
}
void Restaurant::finish_rebuilding() {
    if (game().shown_map() == map()) set_background(game(), nullptr);
    closed() = 0;
}

bool Restaurant::belongs_to_user() { return is_users(*this); }
void Restaurant::update_company_sign() {
    if (!building() || building()->type() != BuildingType::Restaurant) return;
    if (Company* const c = game().company_or_none(company())) game().city(game().current_city())->show_signs(true, *building(), *c);
}
void Restaurant::rename(const char* text) {
    std::strcpy(name(), text);
    building()->show_on_small_map();
}

void Restaurant::forget_rivals() {
    if (!rivals()) return;
    for (int i = 0; i < rivals()->count; ++i) host().release(rivals()->at<void>(i));
    delete_list(rivals().get());
    rivals() = nullptr;
}
int Restaurant::count_rivals() {
    if (!rivals()) rivals() = game().city(city())->posters_from(*building());
    return rivals()->count;
}
} // namespace pc2::sim
