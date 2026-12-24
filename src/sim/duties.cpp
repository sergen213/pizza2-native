// What everybody does in a restaurant. A role's function has two halves: the first decides what comes next when the figure stands
// still, the second looks after it while a motion or a walk goes on.
#include "sim/duties.h"
#include "sim/fights.h"
#include "sim/host.h"
#include "sim/local_list.h"
#include "sim/meals.h"
#include "sim/people_ports.h"

namespace pc2::sim {
namespace {
using enum State;
constexpr int32_t kTurnTo[8] = {0, 2, 4, 6, 1, 3, 5, 7}; // from the direction of a neighbour on the map to that of a motion
constexpr int32_t kStrikeThing = 0x10;

bool is_own(Restaurant& r) { return r.company() == game().own_company(); }
Employee& file_of(Person& p) { return *game().employees().at<Employee>(p.employee()); }

void go_to_exit(Person& p) {
    Node* const n = people_ports().exit(*p.map());
    if (!n) return;
    p.walk_to(n);
    p.set_state(AtExit);
}
void look_around(Person& p, State reason) {
    p.walk_to(p.way_out_of_queue());
    p.set_state(reason);
}
void complain_and_go(Person& p, Bubble b) {
    p.set_bubble(b);
    people_ports().start_countdown(p, Countdown::ShowComplaint);
    p.set_state(GoingToExit);
}
void finish(Person& p, State next) { // of a motion that has lasted long enough
    p.end_pause();
    p.stop_motion();
    p.set_state(next);
}
void do_for(Person& p, int seconds, int32_t motion, State s) {
    p.pause_for(seconds);
    p.start_motion(motion);
    p.set_state(s);
}
void go_away_with_kidnapper(Person& p) {
    p.set_state(GoingToExit);
    p.set_bubble(Bubble::Abducted);
}
bool start_work_somewhere(Person& p, bool staff_areas = false) {
    Node* const n = people_ports().random_tile(*p.map(), staff_areas);
    if (n) p.start_work_at(n);
    return n;
}

// ---- guests ------------------------------------------------------------------------------------------------------------
// Reserves a chair. place() becomes its tile, target() the one in front of it, where one sits down and gets up.
Node* find_chair(Person& p) {
    auto& ports = people_ports();
    Restaurant* const r = game().restaurant_in(*p.pizzeria());
    if (!r) return nullptr;
    int32_t free_chairs;
    Furniture* const chair = ports.reserve_chair(*r, p, free_chairs);
    if (!chair) return nullptr;
    Map& map = *p.map();
    const int x = chair->x(), y = chair->y();
    Tile* t = ports.tile_at(map, x, y);
    p.facing() = ports.chair_direction(t->info->object(), *chair);
    p.place() = t->info->index();
    switch (p.facing()) {
    case 0: t = ports.tile_at(map, x + 3, y); break;
    case 1: t = ports.tile_at(map, x, y - 3); break;
    case 2: t = ports.tile_at(map, x - 2, y + 1); break;
    case 3: t = ports.tile_at(map, x + 1, y + 3); break;
    default: break;
    }
    p.target() = t->info->index();
    return map.node(t->info->node());
}
void give_back_chair(Person& p) {
    Restaurant* const r = game().restaurant_in(*p.pizzeria());
    if (!r) return;
    const int width = p.map()->width();
    Furniture* const chair = people_ports().furniture_on(*r, p.place() % width, p.place() / width);
    if (chair && chair->taken_by() == p.id()) chair->taken_by() = 0;
}
void enter_as_guest(Person& p, Restaurant& r) {
    auto& ports = people_ports();
    ports.count_arrival(r, p.group());
    if (p.fears_gangsters() && ports.count_people(Job::Harass, Role::Punk, r.building().get(), -1)) return look_around(p, AfraidOfGangsters);
    if (!ports.is_open_in(r, 60)) {
        look_around(p, State::ClosingSoon);
        ++r.turned_away();
        return;
    }
    if (!ports.is_warm_enough_for(r, p.group())) {
        look_around(p, State::TooCold);
        ++r.turned_away();
        return;
    }
    Node* const n = find_chair(p);
    if (!n) {
        ++r.no_chair();
        return look_around(p, FoundNothing);
    }
    if (!p.start_work_at(n)) return;
    ports.play_doorbell(&r);
    if (p.is(Role::FatMan)) p.counter() = game().hours_played();
}
void guest(Person& p, Restaurant& r) {
    auto& ports = people_ports();
    if (p.is_moving()) {
        p.leave_if_told();
        return;
    }
    Map& map = *p.map();
    switch (p.state()) {
    case Deciding: return enter_as_guest(p, r);
    case GoingToExit:
        if (Node* const n = ports.exit(map)) p.walk_to(n);
        p.set_state(AtExit);
        return give_back_chair(p);
    case AtExit:
        p.set_bubble(Bubble::None);
        return p.leave_restaurant();
    case GoingToWork: { // sits down
        if (p.leave_if_told()) return;
        const int32_t sit = p.facing() + 0x10;
        p.place_at(ports.centre(map, *map.tile(p.place())));
        p.start_motion(sit);
        p.set_bubble(Bubble::WantsWaiter);
        ports.start_countdown(p, Countdown::ForWaiter);
        return p.set_state(WaitingForWaiter);
    }
    case LeavingTable: {
        ports.forget_sale(r, p);
        constexpr int32_t kAway[4] = {2, 3, 0, 1};
        const int32_t stand = kAway[p.facing()] + 8;
        p.place_at(ports.centre(map, *map.tile(p.target())));
        p.start_motion(stand);
        p.stop_motion();
        return p.set_state(GoingToExit);
    }
    case AfraidOfGangsters: return complain_and_go(p, Bubble::SawGangster);
    case FoundNothing: return complain_and_go(p, Bubble::NoChair);
    case State::ClosingSoon: return complain_and_go(p, Bubble::ClosingSoon);
    case State::TooCold: return complain_and_go(p, Bubble::TooCold);
    default: return p.halt_and_leave();
    }
}

// ---- cook ---------------------------------------------------------------------------------------------------------------
double working_speed(Person& p, Restaurant& r) {
    const double speed = people_ports().speed(file_of(p));
    return people_ports().staff_factor(r) * speed;
}
bool go_to_work_place(Person& p, Restaurant& r) {
    const int32_t tile = *people_ports().work_place(*p.map(), r);
    Node* const n = p.map()->node_of(tile);
    if (!n) {
        p.set_state(GoingToExit);
        return false;
    }
    p.set_speed(working_speed(p, r));
    if (p.is(Role::Waiter)) p.counter() = (people_ports().ability(file_of(p)) >> 4) + 1; // orders at a time
    if (!p.start_work_at(n)) return false;
    p.place() = tile;
    return true;
}
void cook_next(Person& p, Restaurant& r) {
    auto& ports = people_ports();
    if (r.to_cook().count < 1) {
        ++r.idle_cooks();
        return;
    }
    Person* const guest = person(int32_t(r.to_cook().find(0)));
    if (guest && ((guest->map() == r.map() && guest->is(WaitingForPizza)) || guest->is(WaitingForCourier))) {
        if (r.kitchen_stopped()) return;
        const int amount = order_pizza(*guest, *r.building());
        if (!amount) {
            p.set_bubble(Bubble::NoIngredients);
            ports.start_countdown(p, Countdown::ShowComplaint);
            r.kitchen_stopped() = true;
            return;
        }
        p.pause_for(ports.cooking_time(r, file_of(p), amount));
        p.set_state(State::Cooking);
        ports.play(r, Sound::Cooking);
        p.partner() = guest->id();
        p.start_motion(0x0a);
        p.set_bubble(Bubble::None);
    }
    r.to_cook().remove(0);
}
constexpr int32_t kCookWaits = 0x12;
void cook(Person& p, Restaurant& r) {
    auto& ports = people_ports();
    ++r.cook_time();
    if (!p.is_moving()) switch (p.state()) {
    case Deciding: go_to_work_place(p, r); return;
    case GoingToExit: return go_to_exit(p);
    case AtExit:
        p.leave_restaurant();
        return p.end_shift(&r);
    case GoingToWork:
        p.start_motion(kCookWaits);
        return p.set_state(Working);
    case State::Abducted: return go_away_with_kidnapper(p);
    default: return p.halt_and_leave();
    }
    switch (p.state()) {
    case GoingToWork: p.leave_if_told(); return;
    case Working:
        if (!p.leave_if_told()) cook_next(p, r);
        return;
    case State::Cooking: {
        if (!p.pause_over()) return;
        p.end_pause();
        Person& guest = *person(p.partner());
        if (guest.is(WaitingForPizza)) ports.order_to_serve(r, guest);
        else if (guest.is(WaitingForCourier)) ports.order_to_deliver(r, guest);
        p.start_motion(kCookWaits);
        return p.set_state(Working);
    }
    case State::Abducted: return p.stop_walking();
    default: return;
    }
}

// ---- waiter -------------------------------------------------------------------------------------------------------------
constexpr int32_t kTray = 0, kNoTray = 0x10;
int32_t toward_guest(Person& guest) { // the waiter turns to the chair
    constexpr int32_t kDirection[4] = {6, 0, 2, 4};
    return kDirection[guest.facing()];
}
void attend(Person& waiter, Person& guest) {
    waiter.stop_motion();
    waiter.partner() = guest.id();
}
bool take_order(Person& p, Restaurant& r) {
    Person* const guest = people_ports().waiting_guest(r, p);
    if (!guest || !(guest->map() == p.map())) return false;
    guest->set_state(WaitingForPizza);
    p.set_state(GoingToGuest);
    attend(p, *guest);
    p.set_gait(kNoTray);
    p.walk_to(p.map()->node_of(guest->target()));
    return true;
}
bool serve_next(Person& p, Restaurant& r) {
    while (p.orders().count > 0) {
        Person& guest = *person(int32_t(p.orders().find(0)));
        const bool still_here = guest.is(WaitingForPizza) && guest.pizzeria() == r.building();
        if (still_here) {
            p.set_state(Serving);
            attend(p, guest);
            p.set_gait(kTray);
            p.walk_to(p.map()->node_of(guest.target()));
        }
        p.orders().remove(0);
        if (still_here) return true;
    }
    return false;
}
void take_order_or_wait(Person& p, Restaurant& r) {
    if (p.orders().count < p.counter() && take_order(p, r)) return;
    p.stop_motion();
    const int32_t tile = *people_ports().work_place(*p.map(), r);
    Node* const n = p.map()->node_of(tile);
    if (!n) return;
    p.place() = tile;
    p.set_state(GoingToWork);
    p.walk_to(n);
}
void serve_or_wait(Person& p, Restaurant& r) {
    if (serve_next(p, r)) return;
    p.set_gait(kNoTray);
    take_order_or_wait(p, r);
}
void hand_over_plate(Person& p, Restaurant& r) {
    auto& ports = people_ports();
    if (Order* const sale = ports.sale_to(r, p.partner())) ports.take_money(r, sale->booking(), sale->paid());
    Person& guest = *person(p.partner());
    guest.set_bubble(Bubble::None);
    guest.set_state(Eating);
    guest.start_motion(guest.facing() + 0x14);
    guest.set_bubble(Bubble::Empty);
    ports.start_countdown(guest, Countdown::Eat);
    if (is_own(r)) {
        if (guest.is(Role::Celebrity)) {
            ports.task_event(TaskEvent::CelebrityServed);
            ports.task_event(TaskEvent::CelebrityHappy);
        }
        ports.task_note(TaskEvent::PizzaServed, 1);
        ports.task_event(TaskEvent::PizzaServed);
    }
    p.end_pause();
    p.set_bubble(Bubble::None);
    serve_or_wait(p, r);
}
void waiter(Person& p, Restaurant& r) {
    auto& ports = people_ports();
    ++r.waiter_time();
    if (!p.is_moving()) switch (p.state()) {
    case Deciding: go_to_work_place(p, r); return;
    case GoingToExit: return go_to_exit(p);
    case AtExit:
        p.orders().clear();
        p.leave_restaurant();
        return p.end_shift(&r);
    case GoingToWork:
        p.start_motion(0x32);
        p.set_state(Working);
        return hand_back_orders(p, r);
    case GoingToGuest: {
        Person& guest = *person(p.partner());
        if (!guest.is(WaitingForPizza)) return take_order_or_wait(p, r);
        p.start_motion(toward_guest(guest) + 0x18);
        guest.set_bubble(Bubble::None);
        return p.pause_for(5);
    }
    case Serving: {
        Person& guest = *person(p.partner());
        if (!guest.is(WaitingForPizza)) return take_order_or_wait(p, r);
        p.set_state(PuttingDown);
        guest.set_bubble(Bubble::Served);
        p.set_bubble(Bubble::Served);
        p.pause_for(2);
        ports.play(r, Sound::PlateOnTable);
        return p.start_motion(toward_guest(guest) + (p.orders().count < 1 ? 0x28 : 0x20)); // the last plate or one of several
    }
    case State::Abducted: return go_away_with_kidnapper(p);
    default: return p.halt_and_leave();
    }
    switch (p.state()) {
    case GoingToWork: p.leave_if_told(); return;
    case Working: {
        if (p.leave_if_told()) return;
        for (int n = std::min(r.to_serve().count, p.counter()); n > 0; --n) {
            if (Person* const guest = person(int32_t(r.to_serve().find(0)))) p.orders().add(uint32_t(guest->id()));
            r.to_serve().remove(0);
        }
        if (!serve_next(p, r) && !take_order(p, r)) ++r.idle_waiters();
        return;
    }
    case GoingToGuest: {
        Person& guest = *person(p.partner());
        if (p.pause() == -1) { // still on the way
            if (!guest.is(WaitingForPizza)) take_order_or_wait(p, r);
            return;
        }
        if (!p.pause_over()) return;
        guest.set_bubble(Bubble::WantsPizza);
        ports.start_countdown(guest, Countdown::ForPizza);
        p.end_pause();
        p.orders().add(uint32_t(guest.id()));
        return take_order_or_wait(p, r);
    }
    case Serving:
        if (!person(p.partner())->is(WaitingForPizza)) serve_or_wait(p, r);
        return;
    case PuttingDown:
        if (p.pause_over()) hand_over_plate(p, r);
        return;
    case State::Abducted: return p.stop_walking();
    default: return;
    }
}

// ---- errand boy -----------------------------------------------------------------------------------------------------------
// Somebody at home on the phone for whom the food of this restaurant is good enough.
Person* nearest_caller(Person& p, Restaurant& r) {
    auto& ports = people_ports();
    Map& city = *game().city().map();
    Node& here = *city.node(p.building()->node());
    List& buildings = *ports.phoning_buildings(*game().cities().at<City>(p.city()));
    Person* nearest = nullptr;
    int shortest = 99'999'999;
    for (int i = 0; i < buildings.count; ++i) {
        Building* const b = buildings.at<Building>(i);
        if (!b) continue;
        Node& there = *city.node(b->node());
        for (int k = 0; k < b->visitors().count; ++k) {
            Person* const v = visitor(*b, k);
            if (!v || !v->is(WaitingForCourier) || ports.food(r, v->group()) < v->demands()) continue;
            if (const int d = ports.distance(city, here, there); d < shortest) { shortest = d; nearest = v; }
        }
    }
    ports.delete_list(&buildings);
    return nearest;
}
constexpr int32_t kErrandBoyWaits = 0x0a;
void find_place_for_errand_boy(Person& p, Restaurant& r) {
    auto& ports = people_ports();
    Map& map = *p.map();
    if (p.job() == Job::FetchStock) {
        if (Stock* const s = r.stock(p.place()); s && s->amount() > 0) {
            Node* const n = ports.node_before(r, *s);
            if (!n) return;
            p.set_speed(working_speed(p, r));
            p.start_work_at(n);
            return;
        }
    } else if (file_of(p).duty() == Duty::DeliverPizza) {
        if (Node* const n = map.node_of(*ports.work_place(map, r))) p.start_work_at(n);
        return;
    }
    if (Node* const n = ports.random_store_tile(map)) p.start_work_at(n);
    else p.set_state(GoingToExit);
}
void put_down_stock(Person& p, Restaurant& r) {
    auto& ports = people_ports();
    const int32_t place = p.place();
    Stock* const s = r.stock(place);
    p.set_gait(0);
    const bool full = s && s->amount() > 0;
    p.start_motion(full && place % 2 == 0 ? 0x0e : kErrandBoyWaits);
    p.set_state(Working);
    p.pause_for(15);
    if (full) {
        ports.unpack(r, place);
        ports.play(r, Sound::StockDelivered);
    }
    p.set_job(Job::None);
}
void wait_for_errand(Person& p, Restaurant& r) {
    auto& ports = people_ports();
    const Duty duty = file_of(p).duty();
    if (duty == Duty::DeliverPizza) {
        if (r.to_deliver().count > 0) {
            p.orders().clear();
            Person* const guest = person(int32_t(r.to_deliver().find(0)));
            r.to_deliver().remove(0);
            if (guest && guest->is(WaitingForCourier)) {
                p.set_state(GoingToExit);
                p.set_job(Job::DeliverPizza);
                p.stop_motion();
                p.partner() = guest->id();
                constexpr int32_t kWithPizza = 0x20;
                return p.set_gait(kWithPizza);
            }
        }
        if (!p.orders().count)
            if (Person* const guest = nearest_caller(p, r))
                if (Node* const n = p.map()->node_of(*ports.work_place(*p.map(), r))) {
                    p.orders().add(uint32_t(guest->id()));
                    p.set_state(CollectingPizza);
                    p.walk_to(n);
                    return;
                }
    }
    if (duty == Duty::FetchIngredients)
        if (const int place = ports.empty_stock_place(r); place != -1) {
            p.place() = place;
            p.set_job(Job::FetchStock);
            return finish(p, GoingToExit);
        }
    ++r.idle_errand_boys();
    if (p.pause_over()) finish(p, Deciding);
}
void errand_boy(Person& p, Restaurant& r) {
    auto& ports = people_ports();
    ++r.errand_boy_time();
    if (!p.is_moving()) switch (p.state()) {
    case Deciding: return find_place_for_errand_boy(p, r);
    case GoingToExit:
        if (Node* const n = ports.exit(*p.map())) p.walk_to(n);
        return p.set_state(AtExit);
    case AtExit: return p.leave_restaurant();
    case GoingToWork:
        if (p.job() == Job::FetchStock) return put_down_stock(p, r);
        p.start_motion(kErrandBoyWaits);
        p.set_state(Working);
        return p.pause_for(15);
    case State::Abducted: return go_away_with_kidnapper(p);
    case CollectingPizza:
        p.start_motion(kErrandBoyWaits);
        p.set_state(Working);
        for (int i = 0; i < p.orders().count; ++i)
            if (Person& guest = *person(int32_t(p.orders().find(i))); guest.is(WaitingForCourier)) ports.order_to_cook(r, guest);
        return;
    default: return p.halt_and_leave();
    }
    switch (p.state()) {
    case GoingToWork: // only a fight makes him turn round
        if (ports.count_attackers(r) > 0) p.leave_if_told();
        return;
    case Working:
        if (!p.leave_if_told()) wait_for_errand(p, r);
        return;
    case State::Abducted: return p.stop_walking();
    case CollectingPizza:
        if (!p.is_walking()) p.leave_if_told();
        return;
    default: return;
    }
}

// ---- cleaner, manager, officials, mayor ----------------------------------------------------------------------------------------
void cleaner(Person& p, Restaurant& r) {
    auto& ports = people_ports();
    const auto wipe = [&] { if (Object* const dirt = ports.dirt_on(r, p.target())) ports.remove_dirt(r, *dirt); };
    if (!p.is_moving()) switch (p.state()) {
    case Deciding: {
        int32_t tile = 0, direction = 0;
        while (Node* const n = ports.next_dirt(r, p.node(), tile, direction)) {
            p.place() = direction + 0x10;
            p.target() = tile;
            if (p.start_work_at(n)) {
                p.sent_away() = false;
                return;
            }
            wipe(); // nobody can get there
        }
        if (&r == game().shown_restaurant().get()) {
            constexpr int kAllClean = 15;
            ports.say(int(Role::Cleaner), kAllClean);
        }
        p.set_state(GoingToExit);
        p.sent_away() = true;
        return;
    }
    case GoingToExit: return go_to_exit(p);
    case AtExit:
        p.redraw();
        p.set_state(Gone);
        game().people_left() = true;
        return;
    case GoingToWork: {
        const int32_t motion = p.place();
        p.set_state(State::Cleaning);
        p.pause_for(6);
        p.start_motion(motion);
        return ports.play(r, Sound::Cleaning);
    }
    case FoundNothing: return p.set_state(GoingToExit);
    default: return p.halt_and_leave();
    }
    if (p.is(GoingToWork)) p.leave_if_told();
    else if (p.is(State::Cleaning) && !p.leave_if_told() && p.pause_over()) {
        wipe();
        finish(p, Deciding);
    }
}
void visitor_of_rank(Person& p, Restaurant& r) {
    auto& ports = people_ports();
    const bool official = p.is(Role::Official), manager = p.is(Role::Manager), mayor = p.is(Role::Mayor);
    if (!p.is_moving()) switch (p.state()) {
    case Deciding:
        if (!start_work_somewhere(p, manager)) look_around(p, FoundNothing);
        return;
    case GoingToExit: return go_to_exit(p);
    case AtExit:
        p.set_job(Job::None);
        if (official) {
            p.condition() = Condition::None;
            r.official_expected(p.partner()) = false;
        }
        p.leave_restaurant();
        ++game().city().inspections(r.company());
        if (manager) p.end_shift(&r);
        return;
    case GoingToWork: {
        const int32_t look = p.place() + 0x10;
        if (official) ports.hold_inspection(*game().cities().at<City>(p.city()), p.partner(), r, p.condition(), p.target());
        return mayor ? do_for(p, 5, 9, Inspecting) : do_for(p, 12, look, Inspecting);
    }
    case FoundNothing: case AwardingStar: return p.set_state(GoingToExit);
    case State::Abducted:
        if (manager) go_away_with_kidnapper(p);
        return;
    default: return p.halt_and_leave();
    }
    switch (p.state()) {
    case Deciding: p.leave_if_told(); return;
    case GoingToWork:
        if (!p.leave_if_told()) p.place() = p.motion();
        return;
    case Inspecting:
        if (p.leave_if_told() || !p.pause_over()) return;
        p.end_pause();
        p.stop_motion();
        if (!mayor) return p.set_state(--p.counter() == 0 && official ? GoingToExit : Deciding);
        if (ports.award_star(r)) {
            p.set_state(AwardingStar);
            p.start_motion(0x19);
        } else p.set_state(GoingToExit);
        ports.notify(WindowNews::RestaurantRated);
        return;
    case State::Abducted:
        if (manager) p.stop_walking();
        return;
    default: return;
    }
}

// ---- those who mean harm -----------------------------------------------------------------------------------------------------
void searched_by_guard(Person& p) { // then he is thrown out
    if (p.leave_if_told() || !p.pause_over()) return;
    p.stop_motion();
    p.end_pause();
    p.sent_away() = true;
    p.leave_if_told();
}
void be_led_away(Person& p, int32_t gait) {
    p.stop_motion();
    p.set_gait(gait);
    p.set_state(GoingToExit);
}
void raise_hands(Person& p, int32_t motions) {
    p.start_motion(p.place() + motions);
    p.pause_for(1);
    p.set_state(BeingSearched);
}

void punk(Person& p, Restaurant& r) {
    auto& ports = people_ports();
    constexpr int32_t kHandsUp = 0x28, kInHandcuffs = 0x10;
    if (!p.is_moving()) switch (p.state()) {
    case Deciding: {
        ports.task_event(TaskEvent::PunkAtWork, p.id());
        if (p.job() != Job::Harass && p.job() != Job::PlantBomb) return p.halt_and_leave();
        Node* const n = ports.random_spot(*p.map(), p.job() == Job::Harass ? PeoplePorts::Spot::Ground354 : PeoplePorts::Spot::AtWall);
        if (n) p.start_work_at(n);
        else if (p.job() == Job::Harass) p.set_state(GoingToExit);
        else look_around(p, FoundNothing);
        return;
    }
    case GoingToExit: return go_to_exit(p);
    case AtExit:
        p.company() = -1;
        p.set_job(Job::None);
        return p.leave_restaurant();
    case GoingToWork:
        if (p.job() == Job::Harass) {
            p.start_motion(0x20);
            p.set_state(Harassing);
            p.pause_for(15);
            return ports.play(r, Sound::Harassing);
        }
        if (p.job() == Job::PlantBomb) {
            p.start_motion(0x31);
            p.set_state(PlacingBomb);
            Person& bomb = ports.create_object(game().city(), Role(random().in_range(int(Role::StinkBomb), uint32_t(Role::StinkBomb2))), r);
            bomb.place_at(p.node());
            bomb.set_state(Arrived);
            bomb.partner() = p.id();
            return;
        }
        return p.halt_and_leave();
    case FoundNothing: return p.set_state(GoingToExit);
    case Caught: return raise_hands(p, kHandsUp);
    case Surrendered: return p.start_motion(p.place() + kHandsUp);
    default: return p.halt_and_leave();
    }
    switch (p.state()) {
    case GoingToWork: case PlacingBomb: p.leave_if_told(); return;
    case Harassing:
        if (!p.leave_if_told() && p.pause_over()) finish(p, Deciding);
        return;
    case BeingSearched: return searched_by_guard(p);
    case LedAway: return be_led_away(p, kInHandcuffs);
    default: return;
    }
}

bool leaves_something_here(Job j) {
    return j == Job::ReleaseRats || j == Job::ReleaseCockroaches || j == Job::ReleaseWoodworms || j == Job::PlantStinkBomb || j == Job::PlantFireBomb;
}
void open_parcel(Person& p, Restaurant& r) {
    auto& ports = people_ports();
    Game& g = game();
    p.set_gait(0);
    p.set_state(GoingToExit);
    p.set_bubble(Bubble::None);
    const bool own_courier = p.company() == g.own_company();
    const auto leave_here = [&](Role what) { return &ports.create_object(g.city(), what, r); };
    Person* thing = nullptr;
    switch (p.job()) {
    case Job::ReleaseRats: {
        thing = leave_here(Role::Rat);
        constexpr int kReleaseRats = 1;
        if (own_courier) ports.set_goal(kReleaseRats, 1);
        break;
    }
    case Job::ReleaseCockroaches:
        thing = leave_here(Role::Cockroach);
        ports.task_event(TaskEvent::CockroachesReleased, p.id());
        break;
    case Job::ReleaseWoodworms:
        thing = leave_here(Role::Woodworm);
        ports.task_event(TaskEvent::CourierDone, p.id());
        break;
    case Job::PlantStinkBomb: thing = leave_here(Role::SmellBomb); break;
    case Job::PlantFireBomb:
        thing = leave_here(Role::FireBomb);
        ++g.company(p.company())->attacks();
        if (own_courier) {
            constexpr int kPlantFireBombs = 18;
            ports.goal_progress(kPlantFireBombs);
            ports.task_event(TaskEvent::FireBombPlaced, p.id());
        }
        ++g.city().fire_bombs();
        ports.call_off_attacks(*p.building(), true, p);
        break;
    default: return;
    }
    thing->place_at(p.node());
    thing->set_state(Arrived);
    p.set_job(Job::None);
}
void courier(Person& p, Restaurant& r) {
    auto& ports = people_ports();
    constexpr int32_t kHandsUp = 0x40, kInHandcuffs = 0x20;
    if (!p.is_moving()) switch (p.state()) {
    case Deciding:
        if (p.job() == Job::None) return p.set_state(GoingToExit);
        if (!leaves_something_here(p.job())) return p.halt_and_leave();
        ports.change_wariness(r.company(), 5);
        if (!start_work_somewhere(p)) look_around(p, FoundNothing);
        return;
    case GoingToExit: return go_to_exit(p);
    case AtExit:
        p.set_job(Job::None);
        return p.leave_restaurant();
    case GoingToWork:
        if (!leaves_something_here(p.job())) return p.halt_and_leave();
        p.start_motion(0x19);
        p.set_state(Sabotaging);
        return p.pause_for(2);
    case FoundNothing: return p.set_state(GoingToExit);
    case Caught: return raise_hands(p, kHandsUp);
    case Surrendered: return p.start_motion(p.place() + kHandsUp);
    default: return p.halt_and_leave();
    }
    switch (p.state()) {
    case GoingToWork: p.leave_if_told(); return;
    case Sabotaging:
        if (p.leave_if_told() || !leaves_something_here(p.job()) || !p.pause_over()) return;
        p.end_pause();
        p.stop_motion();
        return open_parcel(p, r);
    case BeingSearched: return searched_by_guard(p);
    case LedAway: return be_led_away(p, kInHandcuffs);
    default: return;
    }
}

void bomb(Person& p, Restaurant& r) {
    auto& ports = people_ports();
    const bool moving = p.is_moving();
    if (p.is(DeadVermin)) return;
    if (moving) {
        if (!p.is(Exploding) || !p.is(Role::SmellBomb)) return;
        constexpr int kHoursOfSmell = 5;
        if (game().hours_played() - p.counter() <= kHoursOfSmell) return disgust_guests(p, r);
        p.stop_motion();
        p.end_pause();
        p.redraw();
        return p.set_state(DeadVermin);
    }
    const bool stink_bomb = p.is(Role::StinkBomb) || p.is(Role::StinkBomb2);
    if (p.is(Arrived)) {
        p.start_motion(p.is(Role::StinkBomb2) ? 1 : 0);
        ports.play(r, stink_bomb ? Sound::StinkBomb : p.is(Role::SmellBomb) ? Sound::SmellBomb : Sound::FireBomb);
        p.set_state(Exploding);
        if (stink_bomb) return;
        p.counter() = game().hours_played();
        constexpr int kFire = 7;
        if (p.is(Role::FireBomb)) ports.send_all_out(r, kFire);
    } else if (p.is(Exploding) && stink_bomb) {
        if (Person* const punk = person(p.partner())) {
            ports.stink_bomb_went_off(r);
            punk->stop_motion();
            punk->set_state(GoingToExit);
            punk->set_job(Job::None);
        }
        p.set_state(Exploded);
        p.start_motion(p.is(Role::StinkBomb) ? 2 : 3);
    }
}

// ---- vermin and the exterminator ------------------------------------------------------------------------------------------------
bool is_sprayed(Person& p) {
    if (!p.sprite()) return false;
    Building& b = *p.pizzeria();
    for (int i = 0; i < b.visitors().count; ++i) {
        Person& v = *visitor(b, i);
        if (v.is(Role::Exterminator) && v.is(Spraying) && v.is_near(p, v.job() == Job::HuntVermin ? 80 : 60)) return true;
    }
    return false;
}
Person* vermin_near(Person& exterminator, int32_t& direction) {
    if (!exterminator.sprite()) return nullptr;
    Building& b = *exterminator.pizzeria();
    for (int i = 0; i < b.visitors().count; ++i) {
        Person& v = *visitor(b, i);
        if (!v.is_vermin() || v.is(DeadVermin) || !v.is_near(exterminator, 60)) continue;
        direction = exterminator.direction_to(v);
        return &v;
    }
    return nullptr;
}
void spray_all_near(Person& exterminator) {
    if (!exterminator.sprite()) return;
    LocalList reached;
    Building& b = *exterminator.pizzeria();
    for (int i = 0; i < b.visitors().count; ++i) {
        Person& v = *visitor(b, i);
        if (v.is_vermin() && !v.is(DeadVermin) && v.is_near(exterminator, 60)) reached.add(&v);
    }
    for (int i = 0; i < reached.count; ++i) reached.at<Person>(i)->set_state(Sprayed);
}
bool dies_of_poison(Person& p) {
    p.health() = std::max(p.health() - (p.is(Role::Cockroach) ? 7 : 20), 0);
    p.show_health();
    if (p.health()) return false;
    p.redraw();
    p.set_state(DeadVermin);
    return true;
}
void suffer(Person& p) { // while it stands
    if (is_sprayed(p)) dies_of_poison(p);
    else {
        p.halve_speed();
        p.set_state(Arrived);
    }
}
void flee(Person& p) {
    if (!is_sprayed(p)) return;
    if (!p.is_walking()) p.stop_motion();
    if (dies_of_poison(p)) return;
    p.double_speed();
    Node* const n = people_ports().random_tile(*p.map(), false);
    if (!n) return;
    p.walk_to(n);
    p.set_state(Fleeing);
}
bool run_somewhere(Person& p) {
    Node* const n = people_ports().random_tile(*p.map(), false);
    if (!n) return false;
    p.walk_to(n);
    p.set_state(GoingToWork);
    return true;
}
void rat_or_cockroach(Person& p, Restaurant& r) {
    auto& ports = people_ports();
    const bool moving = p.is_moving();
    if (p.is(DeadVermin)) return;
    if (!moving) switch (p.state()) {
    case GoingToWork: {
        const bool rat = p.is(Role::Rat);
        const int32_t gnaw = p.place() + (rat ? 0x10 : 8);
        ports.play(r, rat ? Sound::Rat : Sound::Cockroach);
        p.set_state(Gnawing);
        p.pause_for(10);
        p.start_motion(gnaw);
        return disgust_guests(p, r);
    }
    case Arrived: run_somewhere(p); return;
    case Sprayed: case Fleeing: return suffer(p);
    default: return;
    }
    switch (p.state()) {
    case GoingToWork: p.place() = p.motion(); return;
    case Gnawing:
        if (p.pause_over()) finish(p, Arrived);
        return;
    case Sprayed: return flee(p);
    case Fleeing:
        if (is_sprayed(p)) dies_of_poison(p);
        return;
    default: return;
    }
}
constexpr int kBite = 5; // percent of the furniture's condition
// False: there is nothing to eat.
bool bite(Person& p, Restaurant& r, bool last) {
    auto& ports = people_ports();
    Furniture* const f = ports.furniture_on(r, p.target());
    if (!f || (!last && f->condition() <= 0)) return false;
    if (f->condition() > kBite) {
        ports.damage(*f, uint8_t(f->condition() - kBite));
        return true;
    }
    ports.damage(*f, 0);
    ports.chase_guests_from(r, *f);
    if (last) ports.play(r, ports.is_seat(*f) ? Sound::SeatBreaks : Sound::ThingBreaks);
    ports.remove_furniture(r, *f);
    return true;
}
void woodworm(Person& p, Restaurant& r) {
    auto& ports = people_ports();
    const bool moving = p.is_moving();
    if (p.is(DeadVermin)) return;
    if (!moving) switch (p.state()) {
    case GoingToWork:
        if (p.job() == Job::Wander) return p.set_state(Arrived);
        if (p.job() != Job::EatFurniture) return;
        p.set_state(EatingFurniture);
        p.pause_for(20);
        p.start_motion(p.place());
        return ports.play(r, Sound::Gnawing);
    case Arrived:
        if (const auto s = ports.random_furniture_to_destroy(*p.map(), p, r); s.node) {
            p.place() = kTurnTo[s.direction] + kStrikeThing;
            p.target() = s.tile;
            p.walk_to(s.node);
            p.set_state(GoingToWork);
            p.set_job(Job::EatFurniture);
        } else if (run_somewhere(p)) p.set_job(Job::Wander);
        return;
    case Sprayed: case Fleeing: return suffer(p);
    default: return;
    }
    switch (p.state()) {
    case EatingFurniture: {
        const bool last = p.pause_over();
        const bool ate = bite(p, r, last);
        return ate && !last ? void() : finish(p, Arrived);
    }
    case Sprayed: return flee(p);
    case Fleeing:
        if (is_sprayed(p)) dies_of_poison(p);
        return;
    default: return;
    }
}
void hunt(Person& p, Restaurant& r, bool begins) {
    Person* const prey = people_ports().nearest_vermin(r, p);
    if (!prey) return begins ? p.set_state(GoingToExit) : void();
    p.target() = prey->id();
    int32_t direction = 0;
    Node* const n = place_beside(p, prey->id(), direction);
    if (begins) n ? void(p.start_work_at(n)) : p.set_state(GoingToExit);
    else if (n) p.walk_to(n);
}
void exterminator(Person& p, Restaurant& r) {
    auto& ports = people_ports();
    constexpr int32_t kSpray = 0x10;
    if (!p.is_moving()) switch (p.state()) {
    case Deciding:
        if (p.job() == Job::HuntVermin) {
            if (ports.count_vermin(r) > 0) hunt(p, r, true);
            else p.set_state(GoingToExit);
        } else if (!start_work_somewhere(p)) p.set_state(GoingToExit);
        return;
    case GoingToExit: return go_to_exit(p);
    case AtExit:
        p.set_job(Job::None);
        return p.leave_restaurant();
    case GoingToWork:
        p.start_motion(p.place() + 8);
        p.set_state(LookingForVermin);
        return p.pause_for(1);
    case Spraying:
        p.start_motion(p.place() + kSpray);
        ports.play(r, Sound::Spraying);
        return spray_all_near(p);
    case DoneSpraying: return p.set_state(Deciding);
    default: return p.halt_and_leave();
    }
    int32_t direction = 0;
    switch (p.state()) {
    case GoingToWork:
        if (p.leave_if_told()) return;
        if (!ports.count_vermin(r)) {
            p.stop_motion();
            p.set_state(GoingToExit);
            if (&r == game().shown_restaurant().get()) {
                constexpr int kAllDead = 15;
                ports.say(int(Role::Exterminator), kAllDead);
            }
            return;
        }
        p.place() = p.motion();
        if (vermin_near(p, direction)) {
            p.place() = direction;
            p.stop_walking();
            p.set_state(Spraying);
        } else if (p.job() == Job::HuntVermin) hunt(p, r, false);
        return;
    case Spraying:
        if (!vermin_near(p, direction)) {
            p.set_state(DoneSpraying);
            p.start_last_part(p.place() + kSpray);
        } else if (p.place() != direction) {
            p.place() = direction;
            p.start_motion(direction + kSpray);
        }
        return;
    case LookingForVermin:
        if (vermin_near(p, direction)) {
            p.place() = direction;
            finish(p, Spraying);
        } else if (p.pause_over()) finish(p, Deciding);
        return;
    default: return;
    }
}

// ---- gangsters, guards, policemen ------------------------------------------------------------------------------------------------
void start_over(Person& p) {
    p.alarm() = -1;
    p.target() = -1;
}
void nothing_to_do_here(Person& p) {
    p.give_up_job();
    p.set_state(GoingToExit);
}
void search_store_room(Person& p, Restaurant& r) {
    auto& ports = people_ports();
    if (!ports.count_suspects(r, p.job())) {
        p.target() = ports.random_full_stock(r);
        Node* const n = ports.node_before(r, *r.stock(p.target()));
        if (!n) return nothing_to_do_here(p);
        if (!p.walk_to(n)) return p.set_state(GoingToExit);
    } else {
        Node* const n = ports.random_tile(*p.map(), false);
        if (!n) return nothing_to_do_here(p);
        p.walk_to(n);
    }
    p.set_state(GoingToWork);
}
Person* victim_here(Person& p, Restaurant& r) {
    Person* const v = person(p.victim());
    return v && v->inside() && v->pizzeria() == r.building() ? v : nullptr;
}
void choose_place(Person& p, Restaurant& r) {
    auto& ports = people_ports();
    Map& map = *p.map();
    const auto any_place = [&] { return random().in_range(1, 100) < 5 ? ports.random_spot(map, PeoplePorts::Spot::Ground354) : ports.random_tile(map, false); };
    const auto work_at = [&](Node* n) { n ? void(p.start_work_at(n)) : nothing_to_do_here(p); };
    switch (p.job()) {
    case Job::None:
        if (!p.is(Role::Guard)) return p.halt_and_leave();
        return p.set_job(Job::Protect);
    case Job::Abduct:
        if (Node* const n = ports.random_spot(map, PeoplePorts::Spot::Ground354)) {
            p.walk_to(n);
            p.set_state(GoingToWork);
        } else p.set_state(GoingToExit);
        return;
    case Job::SmashFurniture: {
        if (p.leave_if_told()) return;
        const auto s = ports.random_furniture_to_destroy(map, p, r);
        if (!s.node) return nothing_to_do_here(p);
        if (!p.start_work_at(s.node)) return;
        p.target() = s.tile;
        p.place() = kTurnTo[s.direction] + kStrikeThing;
        return;
    }
    case Job::WaitForAnybody: // the first place that is chosen does not count
        any_place();
        return work_at(ports.random_tile(map, false));
    case Job::FrightenGuests: case Job::WaitForGang:
        ports.random_tile(map, false);
        return work_at(ports.random_tile(map, false));
    case Job::Protect:
        start_over(p);
        return work_at(any_place());
    case Job::RaidGangsters: case Job::RaidAll: case Job::RaidStockroom: {
        const bool stockroom = p.job() == Job::RaidStockroom;
        if (!ports.count_suspects(r, p.job()) && (!stockroom || !ports.stock_level(r))) {
            look_around(p, NothingFound);
            return lead_away_prisoners(p);
        }
        start_over(p);
        return stockroom ? search_store_room(p, r) : work_at(ports.random_tile(map, false));
    }
    case Job::BeatUp: {
        if (p.leave_if_told()) return;
        int32_t direction = 0;
        Node* const n = victim_here(p, r) ? place_beside(p, p.victim(), direction) : nullptr;
        if (!n) return nothing_to_do_here(p);
        p.walk_to(n);
        if (p.start_work_at(n)) p.place() = kTurnTo[direction] + kStrikeThing;
        return;
    }
    default: return p.halt_and_leave();
    }
}
void begin_work(Person& p, Restaurant& r) {
    auto& ports = people_ports();
    constexpr int32_t kStandArmed = 0x18;
    const auto stand = [&](State s, int seconds) {
        p.start_motion(p.gait() + kStandArmed);
        p.set_state(s);
        p.pause_for(seconds);
    };
    switch (p.job()) {
    case Job::None: case Job::Protect:
        p.start_motion(p.place() + kStandArmed);
        p.set_state(OnGuard);
        return p.pause_for(1);
    case Job::Abduct: return abduct(p, r) ? p.set_state(GoingToExit) : stand(Working, 10);
    case Job::SmashFurniture: {
        Furniture* const f = ports.furniture_on(r, p.target());
        if (!f || f->condition() < 1) return p.set_state(Deciding);
        p.start_motion(p.place());
        return p.set_state(Smashing);
    }
    case Job::FrightenGuests: {
        if (ports.count_guards(r)) return p.set_state(Deciding);
        const int32_t threaten = int32_t(random().in_range(0x30, 0x37)) + p.gait();
        p.set_state(Threatening);
        return p.start_motion(threaten);
    }
    case Job::WaitForGang: case Job::WaitForAnybody: return stand(InWait, 1);
    case Job::RaidStockroom:
        if (!ports.count_suspects(r, p.job()) && p.target() != -1) ports.confiscate(r, p.target());
        return stand(OnGuard, 1);
    case Job::RaidGangsters: case Job::RaidAll: return stand(OnGuard, 1);
    case Job::BeatUp: {
        if (p.leave_if_told()) return;
        Person* const v = victim_here(p, r);
        if (!v) {
            p.give_up_job();
            p.sent_away() = true;
            return;
        }
        Employee& e = file_of(*v);
        ports.set_fitness(e, std::max(e.fitness() / 2, 1));
        p.start_motion(strike_motion(p, *v));
        return p.set_state(Beating);
    }
    default: return p.halt_and_leave();
    }
}
void smash(Person& p, Restaurant& r) {
    auto& ports = people_ports();
    if (p.leave_if_told()) return;
    ports.frighten_guests(r, Bubble::Frightened);
    constexpr int kSmashing = 0;
    const int force = ports.weapon_value(*game().company(p.company()), Role::Thug, kSmashing);
    if (Furniture* const f = ports.furniture_on(r, p.target())) {
        if (f->condition() > force) {
            ports.damage(*f, uint8_t(f->condition() - force));
            p.start_motion(p.place());
            return ports.play(r, Sound::Smashing);
        }
        const bool seat = ports.is_seat(*f);
        ports.damage(*f, 0);
        ports.chase_guests_from(r, *f);
        ports.remove_furniture(r, *f);
        ports.play(r, seat ? Sound::SeatBreaks : Sound::ThingBreaks);
    }
    p.set_state(Deciding);
}
void decide_after_raid(Person& p, Restaurant& r) {
    auto& ports = people_ports();
    const Job j = p.job();
    if (j != Job::RaidGangsters && j != Job::RaidAll && j != Job::RaidStockroom) return p.halt_and_leave();
    if (!ports.count_suspects(r, j) && (j != Job::RaidStockroom || !ports.stock_level(r))) {
        p.set_state(GoingToExit);
        return lead_away_prisoners(p);
    }
    start_over(p);
    if (j == Job::RaidStockroom) return search_store_room(p, r);
    Node* const n = ports.random_tile(*p.map(), false);
    if (!n) return nothing_to_do_here(p);
    p.walk_to(n);
    p.set_state(GoingToWork);
}
void armed_person_stands(Person& p, Restaurant& r) {
    auto& ports = people_ports();
    const bool watchful = p.is(Role::Policeman) || p.is(Role::Guard) || p.is(Role::Gangster);
    switch (p.state()) {
    case Deciding: return choose_place(p, r);
    case GoingToExit: return go_to_exit(p);
    case AtExit:
        if (p.company() == game().own_company()) ports.task_event(TaskEvent::GangsterBack, p.id());
        p.leave_restaurant();
        return p.set_job(Job::None);
    case GoingToWork: return begin_work(p, r);
    case Threatening:
        ports.frighten_guests(r, Bubble::Frightened);
        return nothing_to_do_here(p);
    case Smashing: return smash(p, r);
    case Pursuing:
        if (watchful && !watch(p, r)) p.set_state(FightOver);
        return;
    case Caught:
        if (p.is(Role::Thug)) raise_hands(p, 0x20);
        return;
    case Fighting:
        if (!p.leave_if_told()) fight(p, r);
        return;
    case FightOver: return p.set_state(p.is(Role::Policeman) ? PoliceDeciding : Deciding);
    case NothingFound: return p.set_state(GoingToExit);
    case PoliceDeciding: return decide_after_raid(p, r);
    case Surrendered: return p.start_motion(p.place() + 0x20);
    case Beating:
        if (p.leave_if_told()) return;
        p.give_up_job();
        p.sent_away() = true;
        return;
    default: return p.halt_and_leave();
    }
}
void follow_victim(Person& p, Restaurant& r) {
    if (victim_here(p, r)) {
        if (is_in_reach(p, p.victim())) return p.stop_walking();
        int32_t direction = 0;
        if (Node* const n = place_beside(p, p.victim(), direction)) {
            p.place() = kTurnTo[direction] + kStrikeThing;
            p.walk_to(n);
            return;
        }
    }
    nothing_to_do_here(p);
}
void on_the_way_to_work(Person& p, Restaurant& r) {
    if (p.leave_if_told()) return;
    switch (p.role()) {
    case Role::Policeman: case Role::Guard:
        p.place() = p.motion();
        watch(p, r);
        return;
    case Role::Gangster:
        if (p.job() == Job::WaitForAnybody) return;
        if (p.job() == Job::Abduct) {
            p.place() = p.motion();
            if (!abduct(p, r)) return;
            p.stop_walking();
            return p.set_state(GoingToExit);
        }
        if (p.job() == Job::WaitForGang) {
            p.place() = p.motion();
            watch(p, r);
        } else meet_guards(p, r);
        return;
    case Role::Thug:
        if (p.job() == Job::BeatUp) follow_victim(p, r);
        return;
    default: return;
    }
}
void keep_watch(Person& p, Restaurant& r, State next) {
    if (watch(p, r)) p.end_pause();
    else if (p.pause_over()) finish(p, next);
}
void armed_person_moves(Person& p, Restaurant& r) {
    switch (p.state()) {
    case GoingToWork: return on_the_way_to_work(p, r);
    case Working: // waits for the employee he wants to abduct
        if (p.leave_if_told()) return;
        if (abduction_is_pointless(p, r)) {
            p.give_up_job();
            p.sent_away() = true;
        } else if (abduct(p, r)) {
            p.stop_motion();
            p.set_state(GoingToExit);
        } else if (p.pause_over()) finish(p, Deciding);
        return;
    case Pursuing:
        if (!p.leave_if_told() && !p.is(Role::Thug)) watch(p, r);
        return;
    case OnGuard:
        if (p.leave_if_told()) return;
        if (p.is(Role::Policeman)) keep_watch(p, r, PoliceDeciding);
        else if (p.is(Role::Guard)) keep_watch(p, r, Deciding);
        return;
    case InWait:
        if (p.leave_if_told()) return;
        if (p.job() == Job::WaitForGang) keep_watch(p, r, Deciding);
        else if (p.job() == Job::WaitForAnybody && p.pause_over()) finish(p, Deciding);
        return;
    case BeingSearched: return searched_by_guard(p);
    case Fighting:
        if (!p.leave_if_told()) fight(p, r);
        return;
    case FightOver:
        p.stop_walking();
        return p.set_state(p.is(Role::Policeman) ? PoliceDeciding : Deciding);
    case LedAway: return be_led_away(p, 0x28);
    default: return;
    }
}
void armed_person(Person& p, Restaurant& r) {
    const bool moving = p.is_moving();
    if ((p.is(Role::Gangster) && p.job() == Job::FrightenGuests) || p.is(Role::Thug)) people_ports().alarm_police(game().city(), r);
    if (p.is(Dying)) {
        // The souls of guards and policemen rise until they are out of sight.
        constexpr int kOutOfSight = 350;
        if (moving && (!(p.is(Role::Guard) || p.is(Role::Policeman)) || p.position().y >= kOutOfSight)) return;
        if (moving) p.stop_motion();
        p.set_state(Gone);
        game().people_left() = true;
        return;
    }
    if (moving) armed_person_moves(p, r);
    else armed_person_stands(p, r);
}
} // namespace

void step_inside(Person& p) {
    Restaurant* const r = p.pizzeria() ? game().restaurant_in(*p.pizzeria()) : nullptr;
    if (!r) return;
    switch (p.role()) {
    case Role::Official: case Role::Manager: case Role::Mayor: return visitor_of_rank(p, *r);
    case Role::Policeman: case Role::Guard: case Role::Gangster: case Role::Thug: return armed_person(p, *r);
    case Role::Cleaner: return cleaner(p, *r);
    case Role::Cook: return cook(p, *r);
    case Role::Waiter: return waiter(p, *r);
    case Role::ErrandBoy: return errand_boy(p, *r);
    case Role::Punk: return punk(p, *r);
    case Role::Rat: case Role::Cockroach: return rat_or_cockroach(p, *r);
    case Role::Woodworm: return woodworm(p, *r);
    case Role::Courier: return courier(p, *r);
    case Role::Exterminator: return exterminator(p, *r);
    case Role::StinkBomb: case Role::StinkBomb2: case Role::SmellBomb: case Role::FireBomb: return bomb(p, *r);
    default: return guest(p, *r);
    }
}
} // namespace pc2::sim
