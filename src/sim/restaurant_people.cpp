#include <cstdlib>
#include <cstring>
#include "sim/restaurant_internal.h"

namespace pc2::sim {
namespace {
constexpr Job kJob14{0x0e}, kJob25{0x19}, kJob26{0x1a};      // of gangsters who do not attack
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
int Restaurant::count_harmless_gangsters() { return count(*this, [](Person& p) { return p.role() == Role::Gangster && p.job() == kJob25; }); }
int Restaurant::count_gangsters() {
    return count(*this, [](Person& p) {
        return p.role() == Role::Thug || (p.role() == Role::Gangster && p.job() != kJob14 && p.job() != kJob25 && p.job() != kJob26);
    });
}
int Restaurant::count_enemies(Role of) {
    return count(*this, [of](Person& p) {
        const Role r = p.role();
        const bool enemy = of == Role::Punk ? r == Role::Gangster || r == Role::Thug :
                           (of == Role::Guard || of == Role::Vermin2) && (r == Role::Gangster || r == Role::Thug || r == Role::Courier || r == Role::Punk);
        return enemy && p.state() != State::Down1 && p.state() != State::Down2 && p.condition() != 6 && p.job() != kJob25 && p.job() != kJob26;
    });
}
int Restaurant::count_vermin() {
    if (!building()) return 0;
    int all = 0;
    for (const Role kind : {Role::Vermin3, Role::Vermin2, Role::Vermin1}) all += building()->count_visitors(kind);
    return all;
}
int Restaurant::count_armed() { return building() ? count(*this, [](Person& p) { return p.weapon() != 0; }) : 0; }

// For the waiter: the nearest guest who sits at a table. Guests who are on another map by now leave the list.
Person* Restaurant::nearest_eater(Person& waiter) {
    if (!building()) return nullptr;
    Node* const here = waiter.node();
    Person* nearest = nullptr;
    int shortest = 0;
    for (int i = building()->visitors().count - 1; i >= 0; --i) {
        Person* const p = person(i);
        if (p->state() != State::Eating) continue;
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
    int x = 0, y = 0, shortest = 90'000'000;
    position(hunter, x, y);
    Person* nearest = nullptr;
    int px = 0, py = 0;
    for (int i = 0; i < building()->visitors().count; ++i) {
        Person& p = *person(i);
        if (!p.is_vermin() || !p.figure() || p.state() == State::Vanishing) continue;
        position(p, px, py);
        if (const int distance = std::abs(x - px) * 3 + std::abs(y - py) * 4; distance < shortest) { shortest = distance; nearest = &p; }
    }
    return nearest;
}

void Restaurant::add_order(Person& guest) { orders().add(uint32_t(guest.id())); }
void Restaurant::add_meal(Person& guest) { meals().add(uint32_t(guest.id())); }
void Restaurant::add_replacement(Person& guest) { replacements().add(uint32_t(guest.id())); }
bool Restaurant::is_seat_taken(Furniture& chair, Person* except) {
    for (int i = 0; i < building()->visitors().count; ++i) if (Person* const p = person(i); p != except && p->target() == chair.tile()) return true;
    return false;
}

void Restaurant::expel(Person* p) {
    building()->leave(*p, false);
    ports().delete_person(*p);
}
void Restaurant::expel_intruders() {
    if (!building()) return;
    for (int i = 0; i < building()->visitors().count;) {
        Person* const p = person(i);
        switch (p->role()) {
        case Role::Vermin1: case Role::Vermin2: case Role::Vermin3: case Role::Killer1: case Role::Killer2: case Role::Bomber: case Role::Saboteur:
            expel(p);
            i = 0;
            break;
        default: ++i;
        }
    }
}
// Their victims go on as if nothing had happened.
bool Restaurant::expel_killers() {
    bool any = false;
    {
        const Locked lock(game().figures_lock());
        if (!building()) return false;
        for (int i = building()->visitors().count - 1; i >= 0; --i) {
            Person* const p = person(i);
            if (p->role() != Role::Killer1 && p->role() != Role::Killer2) continue;
            if (Person* const victim = game().people().at<Person>(p->partner()); victim && victim->inside() && victim->pizzeria() == building()) {
                if (ports().is_walking(*victim)) ports().stop_walking(*victim);
                else ports().stop_animation(*victim);
                ports().set_state(*victim, State::Standing);
                ports().set_job(*victim, Job::None);
            }
            expel(p);
            any = true;
        }
    }
    if (any) room_rated() = 0;
    return any;
}

void Restaurant::breed_vermin() {
    if (is_locked() || closed() || building()->count_visitors(Role::Vermin2) >= kMostVermin) return;
    List parents;
    parents.create(0);
    for (int i = 0; i < building()->visitors().count; ++i) if (Person* const p = person(i); p->role() == Role::Vermin2 && p->state() != State::Vanishing) parents.add(p);
    if (parents.count > 0) {
        Person* const parent = parents.at<Person>(int(random().in_range(0, uint32_t(parents.count - 1))));
        Person& young = *game().city(game().current_city())->send_to(*this, Role::Vermin2);
        ports().place(young, parent->node());
        ports().set_state(young, State::Arrived);
        if (building() && building()->count_visitors(Role::Exterminator) > 0) ports().set_dark(young, true);
    }
    parents.destroy();
}
void Restaurant::switch_off(int yes) {
    if (yes != 1) return;
    dark() = 1;
    for (int i = 0; i < building()->visitors().count; ++i) if (Person& p = *person(i); p.is_vermin()) ports().set_dark(p, true);
}
void Restaurant::switch_on(int yes) {
    if (yes != 1) return;
    dark() = 0;
    for (int i = 0; i < building()->visitors().count; ++i) if (Person& p = *person(i); p.is_vermin() && p.figure()) ports().set_dark(p, false);
}

namespace {
void leave_table(Restaurant& r, Person& p) {
    constexpr Bubble kEats{9};
    if (p.bubble() == kEats) if (Cell* const t = ports().leave_seat(p)) r.map()->redraw_table(*t);
}
} // namespace
// Everybody runs away who is a guest or works here.
void Restaurant::frighten_guests(Bubble bubble) {
    const int count = building()->visitors().count;
    if (is_users(*this)) ports().raise(RestaurantPorts::Alarm::Fright, *building());
    bool any = false;
    for (int i = 0; i < count; ++i) {
        Person& p = *person(i);
        if (p.is_outside() || !p.inside() || p.sent_away()) continue;
        switch (p.role()) {
        case Role::Gangster: case Role::Thug: case Role::Courier: case Role::Guard: case Role::Punk: case Role::Policeman:
        case Role::Killer1: case Role::Killer2: case Role::Bomber: case Role::Saboteur: case Role::Vermin1: case Role::Vermin2: case Role::Vermin3: continue;
        default: break;
        }
        p.sent_away() = 1;
        leave_table(*this, p);
        ports().show_bubble(p, bubble);
        ports().remember_visit(p, *this, 0);
        any = true;
        p.last_rating(company()) = 0;
    }
    if (!any) return;
    constexpr int kScreams = 0x25;
    ports().play_sound(*this, kScreams);
    ports().change_reputation(company(), 1);
}
// The chair breaks under a guest.
void Restaurant::lose_chair(Furniture& chair) {
    constexpr Bubble kAnger{0x14};
    for (int i = 0; i < building()->visitors().count; ++i) {
        Person& p = *person(i);
        if (p.role() < Role(0) || p.role() > Role::LastGuest || p.goal() != chair.tile()) continue;
        leave_table(*this, p);
        p.sent_away() = 1;
        ports().show_bubble(p, kAnger);
        p.start_countdown(Countdown::ShowComplaint);
        ports().remember_visit(p, *this, 0);
        p.last_rating(company()) = 20;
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
        else if (!((p.role() >= Role::Killer1 && p.role() <= Role::Saboteur) || p.is_vermin())) break;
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
        ports().stop_planning();
        clear_room(0);
        ports().furnish(*this, company_of(*this).player(), style, floor, walls, money);
        ports().go_on_planning();
    };
    set_pending_change(NoChange);
    switch (change) {
    case Clear: clear_room(0); break;
    case FurnishBySize: ports().furnish_by_size(*this); break;
    case Furnish: furnish(-1, -1, -1, -1); break;
    case FurnishAs: furnish(furnish_style(), furnish_floor(), furnish_walls(), furnish_money()); break;
    case Enlarge: enlarge(); break;
    }
    set_locked(0);
    if (game().shown_restaurant().get() == this) ports().notify(RestaurantPorts::Notice::Rebuilt);
}
void Restaurant::finish_rebuilding() {
    if (game().shown_map() == map()) ports().end_rebuilding_view();
    closed() = 0;
}

bool Restaurant::belongs_to_user() { return is_users(*this); }
void Restaurant::update_company_sign() {
    if (!building() || building()->type() != BuildingType::Restaurant) return;
    if (Company* const c = game().company_or_none(company())) game().city(game().current_city())->show_signs(true, *building(), *c);
}
void Restaurant::rename(const char* text) {
    std::strcpy(name(), text);
    ports().name_changed(*building());
}

void Restaurant::forget_rivals() {
    if (!rivals()) return;
    for (int i = 0; i < rivals()->count; ++i) host().release(rivals()->at<void>(i));
    delete_list(rivals().get());
    rivals() = nullptr;
}
int Restaurant::count_rivals() {
    if (!rivals()) rivals() = ports().find_rivals(*game().city(city()), *building());
    return rivals()->count;
}
} // namespace pc2::sim
