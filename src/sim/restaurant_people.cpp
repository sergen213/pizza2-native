#include <cstdlib>
#include <cstring>
#include "sim/restaurant_internal.h"

namespace pc2::sim {
namespace {
constexpr int kErrand14 = 0x0e, kErrand25 = 0x19, kErrand26 = 0x1a;    // of gangsters who do not attack
constexpr int kMostVermin = 30;
} // namespace

Person* Restaurant::person(int i) { return game().people().at<Person>(int32_t(building()->people().find(i))); }

namespace {
template <class Fits> int count(Restaurant& r, Fits fits) {
    int found = 0;
    for (int i = 0; i < r.building()->people().count; ++i) found += bool(fits(*r.person(i)));
    return found;
}
} // namespace
Person* Restaurant::cleaner() {
    for (int i = 0; i < building()->people().count; ++i) if (Person* const p = person(i); p->kind() == Person::Cleaner) return p;
    return nullptr;
}
int Restaurant::count_guards() { return ports().count_people(*building(), Person::Guard); }
int Restaurant::count_police() { return ports().count_people(*building(), Person::Police); }
int Restaurant::count_harmless_gangsters() { return count(*this, [](Person& p) { return p.kind() == Person::Gangster1 && p.errand() == kErrand25; }); }
int Restaurant::count_gangsters() {
    return count(*this, [](Person& p) {
        return p.kind() == Person::Gangster2 || (p.kind() == Person::Gangster1 && p.errand() != kErrand14 && p.errand() != kErrand25 && p.errand() != kErrand26);
    });
}
int Restaurant::count_enemies(int kind) {
    return count(*this, [kind](Person& p) {
        const int k = p.kind();
        const bool enemy = kind == Person::Beggar ? k == Person::Gangster1 || k == Person::Gangster2 :
                           (kind == Person::Guard || kind == Person::Vermin2) && (k == Person::Gangster1 || k == Person::Gangster2 || k == Person::Gangster3 || k == Person::Beggar);
        return enemy && p.activity() != Person::Down1 && p.activity() != Person::Down2 && p.condition() != 6 && p.errand() != kErrand25 && p.errand() != kErrand26;
    });
}
int Restaurant::count_vermin() {
    if (!building()) return 0;
    int all = 0;
    for (const int kind : {Person::Vermin3, Person::Vermin2, Person::Vermin1}) all += ports().count_people(*building(), kind);
    return all;
}
int Restaurant::count_armed() { return building() ? count(*this, [](Person& p) { return p.weapon() != 0; }) : 0; }

// For the waiter: the nearest guest who sits at a table. Guests who are on another map by now leave the list.
Person* Restaurant::nearest_eater(Person& waiter) {
    if (!building()) return nullptr;
    Node* const here = waiter.node();
    Person* nearest = nullptr;
    int shortest = 0;
    for (int i = building()->people().count - 1; i >= 0; --i) {
        Person* const p = person(i);
        if (p->activity() != Person::Eating) continue;
        if (p->map() != waiter.map()) { ports().remove_person(*building(), *p); continue; }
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
    for (int i = 0; i < building()->people().count; ++i) {
        Person& p = *person(i);
        if (!p.is_vermin() || !p.figure() || p.activity() == Person::Vanishing) continue;
        position(p, px, py);
        if (const int distance = std::abs(x - px) * 3 + std::abs(y - py) * 4; distance < shortest) { shortest = distance; nearest = &p; }
    }
    return nearest;
}

void Restaurant::add_order(Person& guest) { orders().add(uint32_t(guest.id())); }
void Restaurant::add_meal(Person& guest) { meals().add(uint32_t(guest.id())); }
void Restaurant::add_replacement(Person& guest) { replacements().add(uint32_t(guest.id())); }
bool Restaurant::is_seat_taken(Furniture& chair, Person* except) {
    for (int i = 0; i < building()->people().count; ++i) if (Person* const p = person(i); p != except && p->seat() == chair.tile()) return true;
    return false;
}

void Restaurant::expel(Person* p) {
    ports().expel_person(*building(), *p);
    ports().delete_person(*p);
}
void Restaurant::expel_intruders() {
    if (!building()) return;
    for (int i = 0; i < building()->people().count;) {
        Person* const p = person(i);
        switch (p->kind()) {
        case Person::Vermin1: case Person::Vermin2: case Person::Vermin3: case Person::Killer1: case Person::Killer2: case Person::Bomber: case Person::Saboteur:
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
        const Locked lock(game().map_lock());
        if (!building()) return false;
        for (int i = building()->people().count - 1; i >= 0; --i) {
            Person* const p = person(i);
            if (p->kind() != Person::Killer1 && p->kind() != Person::Killer2) continue;
            if (Person* const victim = game().people().at<Person>(p->victim()); victim && victim->building() && victim->last_building() == building()) {
                if (ports().is_walking(*victim)) ports().stop_walking(*victim);
                else ports().stop_animation(*victim);
                ports().set_activity(*victim, Person::Standing);
                ports().set_errand(*victim, Person::NoErrand);
            }
            expel(p);
            any = true;
        }
    }
    if (any) room_rated() = 0;
    return any;
}

void Restaurant::breed_vermin() {
    if (is_locked() || closed() || ports().count_people(*building(), Person::Vermin2) >= kMostVermin) return;
    List parents;
    parents.create(0);
    for (int i = 0; i < building()->people().count; ++i) if (Person* const p = person(i); p->kind() == Person::Vermin2 && p->activity() != Person::Vanishing) parents.add(p);
    if (parents.count > 0) {
        Person* const parent = parents.at<Person>(int(random().in_range(0, uint32_t(parents.count - 1))));
        Person& young = *ports().create_person(*game().city(game().city_number()), Person::Vermin2, *this);
        ports().place(young, parent->node());
        ports().set_activity(young, Person::Arriving);
        if (building() && ports().count_people(*building(), Person::Exterminator) > 0) ports().set_dark(young, true);
    }
    parents.destroy();
}
void Restaurant::switch_off(int yes) {
    if (yes != 1) return;
    dark() = 1;
    for (int i = 0; i < building()->people().count; ++i) if (Person& p = *person(i); p.is_vermin()) ports().set_dark(p, true);
}
void Restaurant::switch_on(int yes) {
    if (yes != 1) return;
    dark() = 0;
    for (int i = 0; i < building()->people().count; ++i) if (Person& p = *person(i); p.is_vermin() && p.figure()) ports().set_dark(p, false);
}

namespace {
void leave_table(Restaurant& r, Person& p) {
    constexpr int kEatingBubble = 9;
    if (p.bubble() == kEatingBubble) if (Cell* const t = ports().leave_seat(p)) ports().redraw_table(*r.map(), *t);
}
} // namespace
// Everybody runs away who is a guest or works here.
void Restaurant::frighten_guests(int bubble) {
    const int count = building()->people().count;
    if (is_users(*this)) ports().raise(RestaurantPorts::Alarm::Fright, *building());
    bool any = false;
    for (int i = 0; i < count; ++i) {
        Person& p = *person(i);
        if (p.is_outside() || !p.building() || p.has_to_leave()) continue;
        switch (p.kind()) {
        case Person::Gangster1: case Person::Gangster2: case Person::Gangster3: case Person::Guard: case Person::Beggar: case Person::Police:
        case Person::Killer1: case Person::Killer2: case Person::Bomber: case Person::Saboteur: case Person::Vermin1: case Person::Vermin2: case Person::Vermin3: continue;
        }
        p.has_to_leave() = 1;
        leave_table(*this, p);
        ports().show_bubble(p, bubble);
        ports().remember_visit(p, *this, 0);
        any = true;
        p.opinion(company()) = 0;
    }
    if (!any) return;
    constexpr int kScreams = 0x25;
    ports().play_sound(*this, kScreams);
    ports().change_reputation(company(), 1);
}
// The chair breaks under a guest.
void Restaurant::lose_chair(Furniture& chair) {
    constexpr int kAnger = 0x14;
    for (int i = 0; i < building()->people().count; ++i) {
        Person& p = *person(i);
        if (p.kind() < 0 || p.kind() > Person::LastGuest || p.target() != chair.tile()) continue;
        leave_table(*this, p);
        p.has_to_leave() = 1;
        ports().show_bubble(p, kAnger);
        ports().set_patience(p, 7);
        ports().remember_visit(p, *this, 0);
        p.opinion(company()) = 20;
    }
}

bool Restaurant::is_locked() { return !building() || building()->locked(); }
void Restaurant::set_locked(int locked) { building()->locked() = locked; }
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
    const int count = building()->people().count;
    for (int i = 0; i < count; ++i) person(i)->has_to_leave() = 1;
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
    const int count = building()->people().count;
    int i = count - 1;
    for (; i >= 0; --i) {
        Person& p = *person(i);
        if (!p.building()) ports().expel_person(*building(), p); // left over by mistake
        else if (!((p.kind() >= Person::Killer1 && p.kind() <= Person::Saboteur) || p.is_vermin())) break;
    }
    if (i >= 0) {
        for (int k = 0; k < count; ++k) person(k)->has_to_leave() = 1;
        return 0;
    }
    if (pending_change() == Hold) return 1;
    if (pending_change() == BlowUp) {
        ports().blow_up(*game().city(game().city_number()), *building());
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
    if (!building() || building()->use() != Building::RestaurantUse) return;
    if (Company* const c = game().company(company())) ports().show_company_sign(*game().city(game().city_number()), *building(), *c);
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
