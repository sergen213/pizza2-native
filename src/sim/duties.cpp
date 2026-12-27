// What everybody does in a restaurant. A role's function has two halves: the first decides what comes next when the figure stands
// still, the second looks after it while a motion or a walk goes on.
#include "sim/duties.h"
#include "sim/company.h"
#include "sim/fights.h"
#include "sim/game_queries.h"
#include "sim/goals.h"
#include "sim/host.h"
#include "sim/local_list.h"
#include "sim/map.h"
#include "sim/meals.h"
#include "sim/missions.h"
#include "sim/people_internal.h"
#include "sim/rivals.h"

namespace pc2::sim {
namespace {
using enum State;
constexpr int32_t kTurnTo[8] = {0, 2, 4, 6, 1, 3, 5, 7}; // from the direction of a neighbour on the map to that of a motion
constexpr int32_t kStrikeThing = 0x10;
constexpr int32_t kAbducting = 10, kGnawing = 10, kEating = 20;     // how long, for Person::pause_for()

bool is_own(Restaurant& r) { return r.company() == game().own_player_company(); }
Employee& file_of(Person& p) { return *game().staff().at<Employee>(p.employee()); }

void go_to_exit(Person& p) {
    Node* const n = p.map()->random_exit();
    if (!n) return;
    p.walk_to(n);
    p.set_state(AtExit);
}
struct Stand { Node* node; int32_t tile, direction; };
Stand furniture_to_destroy(Map& map, Person& p, Restaurant& r) {
    Stand s{};
    s.node = map.beside_nearest_furniture(p, r, s.tile, s.direction);
    return s;
}
void look_around(Person& p, State reason) {
    p.walk_to(p.way_out_of_queue());
    p.set_state(reason);
}
void complain_and_go(Person& p, Bubble b) {
    p.set_bubble(b);
    p.start_countdown(Countdown::ShowComplaint);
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
    Node* const n = p.map()->random_floor(false, staff_areas, staff_areas);
    if (n) p.start_work_at(n);
    return n;
}

// ---- guests ------------------------------------------------------------------------------------------------------------
// Reserves a chair. goal() becomes its tile, target() the one in front of it, where one sits down and gets up.
Node* find_chair(Person& p) {
    Restaurant* const r = game().restaurant_in(*p.pizzeria());
    if (!r) return nullptr;
    int32_t free_chairs;
    Furniture* const chair = r->find_free_chair(&p, true, &free_chairs);
    if (!chair) return nullptr;
    Map& map = *p.map();
    const int x = chair->column(), y = chair->row();
    Cell* t = map.cell(x, y);
    p.facing() = direction_of(game(), t->state->object.sprite, chair->type(), chair->variant());
    p.goal() = t->state->number;
    switch (p.facing()) {
    case 0: t = map.cell(x + 3, y); break;
    case 1: t = map.cell(x, y - 3); break;
    case 2: t = map.cell(x - 2, y + 1); break;
    case 3: t = map.cell(x + 1, y + 3); break;
    default: break;
    }
    p.target() = t->state->number;
    return footpath(map, t->state->node);
}
void give_back_chair(Person& p) {
    Restaurant* const r = game().restaurant_in(*p.pizzeria());
    if (!r) return;
    const int width = p.map()->columns();
    Furniture* const chair = r->furniture_at(p.goal() % width, p.goal() / width);
    if (chair && chair->taken_by() == p.id()) chair->taken_by() = 0;
}
void enter_as_guest(Person& p, Restaurant& r) {
    r.guest_came(p.guest_group());
    if (p.fears_gangsters() && count_at_work(game(), Job::Harass, Role::Punk, r.building().get(), -1)) return look_around(p, AfraidOfGangsters);
    constexpr int kMinutesAhead = 60;
    if (!r.is_open(kMinutesAhead)) {
        look_around(p, State::ClosingSoon);
        ++r.report().closed;
        return;
    }
    if (!r.is_warm_enough(p.guest_group())) {
        look_around(p, State::TooCold);
        ++r.report().closed;
        return;
    }
    Node* const n = find_chair(p);
    if (!n) {
        ++r.report().no_seat;
        return look_around(p, FoundNothing);
    }
    if (!p.start_work_at(n)) return;
    window_ports().sound().adapt_ambience(&r);
    if (p.is(Role::FatMan)) p.counter() = int32_t(game().clock().total_hours);
}
void guest(Person& p, Restaurant& r) {
    if (p.is_moving()) {
        p.leave_if_told();
        return;
    }
    Map& map = *p.map();
    switch (p.state()) {
    case Deciding: return enter_as_guest(p, r);
    case GoingToExit:
        if (Node* const n = map.random_exit()) p.walk_to(n);
        p.set_state(AtExit);
        return give_back_chair(p);
    case AtExit:
        p.set_bubble(Bubble::None);
        return p.leave_restaurant();
    case GoingToWork: { // sits down
        if (p.leave_if_told()) return;
        const int32_t sit = p.facing() + motion::kGuestSits;
        p.place_at(map.middle(*map.cell(p.goal())));
        p.start_motion(sit);
        p.set_bubble(Bubble::WantsWaiter);
        p.start_countdown(Countdown::ForWaiter);
        return p.set_state(WaitingForWaiter);
    }
    case LeavingTable: {
        r.remove_served(p);
        constexpr int32_t kAway[4] = {2, 3, 0, 1};
        const int32_t stand = kAway[p.facing()] + 8;
        p.place_at(map.middle(*map.cell(p.target())));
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
    const double speed = file_of(p).speed();
    return r.speed_factor() * speed;
}
bool go_to_work_place(Person& p, Restaurant& r) {
    const int32_t tile = *p.map()->random_kitchen_cell(r);
    Node* const n = footpath_at(*p.map(), tile);
    if (!n) {
        p.set_state(GoingToExit);
        return false;
    }
    p.set_speed(working_speed(p, r));
    if (p.is(Role::Waiter)) p.counter() = (file_of(p).ability() >> 4) + 1; // orders at a time
    if (!p.start_work_at(n)) return false;
    p.goal() = tile;
    return true;
}
void cook_next(Person& p, Restaurant& r) {
    if (r.orders().count < 1) {
        ++r.report().idle[int(Profession::Cook)];
        return;
    }
    Person* const guest = person(int32_t(r.orders().find(0)));
    if (guest && ((guest->map() == r.map() && guest->is(WaitingForPizza)) || guest->is(WaitingForCourier))) {
        if (r.sold_out_told()) return;
        const int amount = order_pizza(*guest, *r.building());
        if (!amount) {
            p.set_bubble(Bubble::NoIngredients);
            p.start_countdown(Countdown::ShowComplaint);
            r.sold_out_told() = true;
            return;
        }
        p.pause_for(r.baking_time(&file_of(p), amount));
        p.set_state(State::Baking);
        play(r, Noise::Cooking);
        p.partner() = guest->id();
        p.start_motion(motion::facing(motion::kCookBakes, Heading::DownRight));
        p.set_bubble(Bubble::None);
    }
    r.orders().remove(0);
}
constexpr int32_t kCookWaits = motion::facing(motion::kCookStands, Heading::DownRight);
void cook(Person& p, Restaurant& r) {
    ++r.report().present[int(Profession::Cook)];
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
    case State::Baking: {
        if (!p.pause_over()) return;
        p.end_pause();
        Person& guest = *person(p.partner());
        if (guest.is(WaitingForPizza)) r.add_meal(guest);
        else if (guest.is(WaitingForCourier)) r.add_delivery(guest);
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
    Person* const guest = r.nearest_waiting_guest(p);
    if (!guest || !(guest->map() == p.map())) return false;
    guest->set_state(WaitingForPizza);
    p.set_state(GoingToGuest);
    attend(p, *guest);
    p.set_gait(kNoTray);
    p.walk_to(footpath_at(*p.map(), guest->target()));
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
            p.walk_to(footpath_at(*p.map(), guest.target()));
        }
        p.orders().remove(0);
        if (still_here) return true;
    }
    return false;
}
void take_order_or_wait(Person& p, Restaurant& r) {
    if (p.orders().count < p.counter() && take_order(p, r)) return;
    p.stop_motion();
    const int32_t tile = *p.map()->random_kitchen_cell(r);
    Node* const n = footpath_at(*p.map(), tile);
    if (!n) return;
    p.goal() = tile;
    p.set_state(GoingToWork);
    p.walk_to(n);
}
void serve_or_wait(Person& p, Restaurant& r) {
    if (serve_next(p, r)) return;
    p.set_gait(kNoTray);
    take_order_or_wait(p, r);
}
void hand_over_plate(Person& p, Restaurant& r) {
    if (Order* const o = r.order_of(p.partner())) r.earn(o->sale.group, o->sale.revenue, kAll);
    Person& guest = *person(p.partner());
    guest.set_bubble(Bubble::None);
    guest.set_state(Eating);
    guest.start_motion(guest.facing() + motion::kGuestEats);
    guest.set_bubble(Bubble::Empty);
    guest.start_countdown(Countdown::Eat);
    if (is_own(r)) {
        if (guest.is(Role::Celebrity)) {
            game().missions().check(Mission::PoisonCelebrity);
            game().missions().check(Mission::CelebrityComes);
        }
        game().missions().note(Mission::ManyGuestsAtOnce, 1);
        game().missions().check(Mission::ManyGuestsAtOnce);
    }
    p.end_pause();
    p.set_bubble(Bubble::None);
    serve_or_wait(p, r);
}
void waiter(Person& p, Restaurant& r) {
    ++r.report().present[int(Profession::Waiter)];
    if (!p.is_moving()) switch (p.state()) {
    case Deciding: go_to_work_place(p, r); return;
    case GoingToExit: return go_to_exit(p);
    case AtExit:
        p.orders().clear();
        p.leave_restaurant();
        return p.end_shift(&r);
    case GoingToWork:
        p.start_motion(motion::facing(motion::kWaiterStands, Heading::DownRight));
        p.set_state(Working);
        return hand_back_orders(p, r);
    case GoingToGuest: {
        Person& guest = *person(p.partner());
        if (!guest.is(WaitingForPizza)) return take_order_or_wait(p, r);
        p.start_motion(toward_guest(guest) + motion::kWaiterTakesOrder);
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
        play(r, Noise::PlateOnTable);
        return p.start_motion(toward_guest(guest) + (p.orders().count < 1 ? motion::kWaiterPutsDownLastPizza : motion::kWaiterPutsDownPizza));
    }
    case State::Abducted: return go_away_with_kidnapper(p);
    default: return p.halt_and_leave();
    }
    switch (p.state()) {
    case GoingToWork: p.leave_if_told(); return;
    case Working: {
        if (p.leave_if_told()) return;
        for (int n = std::min(r.meals().count, p.counter()); n > 0; --n) {
            if (Person* const guest = person(int32_t(r.meals().find(0)))) p.orders().add(uint32_t(guest->id()));
            r.meals().remove(0);
        }
        if (!serve_next(p, r) && !take_order(p, r)) ++r.report().idle[int(Profession::Waiter)];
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
        guest.start_countdown(Countdown::ForPizza);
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
    Map& city = *game().played_city().map();
    Node& here = *footpath(city, p.building()->door());
    List& buildings = *game().cities().at<City>(p.city())->phoning_buildings();
    Person* nearest = nullptr;
    constexpr int kFartherThanAny = 99'999'999;
    int shortest = kFartherThanAny;
    for (int i = 0; i < buildings.count; ++i) {
        Building* const b = buildings.at<Building>(i);
        if (!b) continue;
        Node* const there = footpath(city, b->door());
        if (!there) continue;                               // no way leads to it
        for (int k = 0; k < b->visitors().count; ++k) {
            Person* const v = visitor(*b, k);
            if (!v || !v->is(WaitingForCourier) || r.menu_rating(v->guest_group()) < v->expected_rating()) continue;
            if (const int d = city.step_cost(here, *there); d < shortest) { shortest = d; nearest = v; }
        }
    }
    delete_list(&buildings);
    return nearest;
}
constexpr int32_t kErrandBoyWaits = motion::facing(motion::kErrandBoyStands, Heading::DownRight);
constexpr int kStepsForWork = 15;
void find_place_for_errand_boy(Person& p, Restaurant& r) {
    Map& map = *p.map();
    if (p.job() == Job::FillStock) {
        if (Stock* const s = r.stock(p.goal()); s && s->grams > 0) {
            Node* const n = r.beside_stock(s);
            if (!n) return;
            p.set_speed(working_speed(p, r));
            p.start_work_at(n);
            return;
        }
    } else if (file_of(p).duty() == Duty::AnswerPhone) {
        if (Node* const n = footpath_at(map, *map.random_kitchen_cell(r))) p.start_work_at(n);
        return;
    }
    if (Node* const n = map.random_store_floor()) p.start_work_at(n);
    else p.set_state(GoingToExit);
}
void put_down_stock(Person& p, Restaurant& r) {
    const int32_t place = p.goal();
    Stock* const s = r.stock(place);
    p.set_gait(0);
    const bool full = s && s->grams > 0;
    p.start_motion(full && place % 2 == 0 ? motion::facing(motion::kErrandBoyStands, Heading::UpLeft) : kErrandBoyWaits);
    p.set_state(Working);
    p.pause_for(kStepsForWork);
    if (full) {
        r.deliver(place);
        play(r, Noise::StockDelivered);
    }
    p.set_job(Job::None);
}
void wait_for_errand(Person& p, Restaurant& r) {
    const Duty duty = file_of(p).duty();
    if (duty == Duty::AnswerPhone) {
        if (r.deliveries().count > 0) {
            p.orders().clear();
            Person* const guest = person(int32_t(r.deliveries().find(0)));
            r.deliveries().remove(0);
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
                if (Node* const n = footpath_at(*p.map(), *p.map()->random_kitchen_cell(r))) {
                    p.orders().add(uint32_t(guest->id()));
                    p.set_state(CollectingPizza);
                    p.walk_to(n);
                    return;
                }
    }
    if (duty == Duty::FetchStock)
        if (const int place = r.choose_empty_stock(); place != -1) {
            p.goal() = place;
            p.set_job(Job::FillStock);
            return finish(p, GoingToExit);
        }
    ++r.report().idle[int(Profession::ErrandBoy)];
    if (p.pause_over()) finish(p, Deciding);
}
void errand_boy(Person& p, Restaurant& r) {
    ++r.report().present[int(Profession::ErrandBoy)];
    if (!p.is_moving()) switch (p.state()) {
    case Deciding: return find_place_for_errand_boy(p, r);
    case GoingToExit:
        if (Node* const n = p.map()->random_exit()) p.walk_to(n);
        return p.set_state(AtExit);
    case AtExit: return p.leave_restaurant();
    case GoingToWork:
        if (p.job() == Job::FillStock) return put_down_stock(p, r);
        p.start_motion(kErrandBoyWaits);
        p.set_state(Working);
        return p.pause_for(kStepsForWork);
    case State::Abducted: return go_away_with_kidnapper(p);
    case CollectingPizza:
        p.start_motion(kErrandBoyWaits);
        p.set_state(Working);
        for (int i = 0; i < p.orders().count; ++i)
            if (Person& guest = *person(int32_t(p.orders().find(i))); guest.is(WaitingForCourier)) r.add_order(guest);
        return;
    default: return p.halt_and_leave();
    }
    switch (p.state()) {
    case GoingToWork: // only a fight makes him turn round
        if (r.count_attackers() > 0) p.leave_if_told();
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
    const auto wipe = [&] { if (Furniture* const dirt = r.litter_on(p.target())) r.remove_litter(dirt); };
    if (!p.is_moving()) switch (p.state()) {
    case Deciding: {
        int32_t tile = 0;
        uint32_t direction = 0;
        while (Node* const n = r.nearest_litter(*p.node(), &tile, &direction)) {
            p.goal() = int32_t(direction) + motion::kCleanerWipes;
            p.target() = tile;
            if (p.start_work_at(n)) {
                p.sent_away() = false;
                return;
            }
            wipe(); // nobody can get there
        }
        if (&r == game().shown_restaurant().get()) {
            window_ports().sound().say(int32_t(Role::Cleaner), sentence::kAllDone, true);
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
        const int32_t motion = p.goal();
        p.set_state(State::Cleaning);
        p.pause_for(6);
        p.start_motion(motion);
        return play(r, Noise::Cleaning);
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
            r.official_expected()[p.partner()] = false;
        }
        p.leave_restaurant();
        ++game().played_city().events()[0][r.company()];
        if (manager) p.end_shift(&r);
        return;
    case GoingToWork: {
        constexpr int kLongLook = 12, kMayorLooks = 5;
        const int32_t write = p.goal() + motion::kVisitorWrites;
        if (official) game().cities().at<City>(p.city())->finish_inspection(Office(p.partner()), r, int32_t(p.condition()), p.target());
        return mayor ? do_for(p, kMayorLooks, motion::facing(motion::kVisitorStands, Heading::Down), Inspecting) : do_for(p, kLongLook, write, Inspecting);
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
        if (!p.leave_if_told()) p.goal() = p.motion();
        return;
    case Inspecting:
        if (p.leave_if_told() || !p.pause_over()) return;
        p.end_pause();
        p.stop_motion();
        if (!mayor) return p.set_state(--p.counter() == 0 && official ? GoingToExit : Deciding);
        if (r.update_stars()) {
            p.set_state(AwardingStar);
            p.start_motion(motion::facing(motion::kMayorAwardsStar, Heading::Down));
        } else p.set_state(GoingToExit);
        tell_window(game().main_window(), kStarsHaveChanged);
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
    p.start_motion(p.goal() + motions);
    p.pause_for(1);
    p.set_state(BeingSearched);
}

void punk(Person& p, Restaurant& r) {
    constexpr int32_t kHandsUp = 0x28, kInHandcuffs = 0x10;
    if (!p.is_moving()) switch (p.state()) {
    case Deciding: {
        game().missions().check(Mission::SendPunk, p.id());
        if (p.job() != Job::Harass && p.job() != Job::PlantBomb) return p.halt_and_leave();
        Node* const n = p.map()->random_place(p.job() == Job::Harass ? Map::Place::Outside : Map::Place::BehindGuests);
        if (n) p.start_work_at(n);
        else if (p.job() == Job::Harass) p.set_state(GoingToExit);
        else look_around(p, FoundNothing);
        return;
    }
    case GoingToExit: return go_to_exit(p);
    case AtExit:
        p.hired_by() = -1;
        p.set_job(Job::None);
        return p.leave_restaurant();
    case GoingToWork:
        if (p.job() == Job::Harass) {
            p.start_motion(motion::kPunkThreatens);
            p.set_state(Harassing);
            p.pause_for(kStepsForWork);
            return play(r, Noise::Harassing);
        }
        if (p.job() == Job::PlantBomb) {
            p.start_motion(motion::kPunkSprays);
            p.set_state(PlacingBomb);
            Person& bomb = *game().played_city().send_to(r, Role(random().in_range(int(Role::Graffiti), uint32_t(Role::Graffiti2))));
            bomb.place_at(p.node());
            bomb.set_state(Arrived);
            bomb.partner() = p.id();
            return;
        }
        return p.halt_and_leave();
    case FoundNothing: return p.set_state(GoingToExit);
    case Caught: return raise_hands(p, kHandsUp);
    case Surrendered: return p.start_motion(p.goal() + kHandsUp);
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
    Game& g = game();
    p.set_gait(0);
    p.set_state(GoingToExit);
    p.set_bubble(Bubble::None);
    const bool own_courier = p.hired_by() == g.own_player_company();
    const auto leave_here = [&](Role what) { return g.played_city().send_to(r, what); };
    Person* thing = nullptr;
    switch (p.job()) {
    case Job::ReleaseRats: {
        thing = leave_here(Role::Rat);
        constexpr int kReleaseRats = 1;
        if (own_courier) users_goals().set_progress(kReleaseRats, 1);
        break;
    }
    case Job::ReleaseCockroaches:
        thing = leave_here(Role::Cockroach);
        game().missions().check(Mission::SendCockroach, p.id());
        break;
    case Job::ReleaseWoodworms:
        thing = leave_here(Role::Woodworm);
        game().missions().check(Mission::SendWoodworm, p.id());
        break;
    case Job::PlantStinkBomb: thing = leave_here(Role::StinkBomb); break;
    case Job::PlantFireBomb:
        thing = leave_here(Role::Bomb);
        ++g.company_or_none(p.hired_by())->bombs_set();
        if (own_courier) {
            constexpr int kPlantFireBombs = 18;
            users_goals().add_progress(kPlantFireBombs);
            game().missions().check(Mission::BombRestaurant, p.id());
        }
        ++g.played_city().fire_bombs();
        give_up_jobs_at(game(), p.building().get(), true, &p);
        break;
    default: return;
    }
    thing->place_at(p.node());
    thing->set_state(Arrived);
    p.set_job(Job::None);
}
void courier(Person& p, Restaurant& r) {
    constexpr int32_t kHandsUp = 0x40, kInHandcuffs = 0x20;
    if (!p.is_moving()) switch (p.state()) {
    case Deciding:
        if (p.job() == Job::None) return p.set_state(GoingToExit);
        if (!leaves_something_here(p.job())) return p.halt_and_leave();
        game().rivals()->change_anger_of(r.company(), 5);
        if (!start_work_somewhere(p)) look_around(p, FoundNothing);
        return;
    case GoingToExit: return go_to_exit(p);
    case AtExit:
        p.set_job(Job::None);
        return p.leave_restaurant();
    case GoingToWork:
        if (!leaves_something_here(p.job())) return p.halt_and_leave();
        p.start_motion(motion::facing(motion::kCourierPutsDownParcel, Heading::Down));
        p.set_state(Sabotaging);
        return p.pause_for(2);
    case FoundNothing: return p.set_state(GoingToExit);
    case Caught: return raise_hands(p, kHandsUp);
    case Surrendered: return p.start_motion(p.goal() + kHandsUp);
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
    const bool moving = p.is_moving();
    if (p.is(DeadVermin)) return;
    if (moving) {
        if (!p.is(Exploding) || !p.is(Role::StinkBomb)) return;
        constexpr int kHoursOfSmell = 5;
        if (int32_t(game().clock().total_hours) - p.counter() <= kHoursOfSmell) return disgust_guests(p, r);
        p.stop_motion();
        p.end_pause();
        p.redraw();
        return p.set_state(DeadVermin);
    }
    const bool stink_bomb = p.is(Role::Graffiti) || p.is(Role::Graffiti2);
    if (p.is(Arrived)) {
        p.start_motion(p.is(Role::Graffiti2) ? 1 : 0);
        play(r, stink_bomb ? Noise::Graffiti : p.is(Role::StinkBomb) ? Noise::StinkBomb : Noise::FireBomb);
        p.set_state(Exploding);
        if (stink_bomb) return;
        p.counter() = int32_t(game().clock().total_hours);
        constexpr int kFire = 7;
        if (p.is(Role::Bomb)) r.request_change(kFire);
    } else if (p.is(Exploding) && stink_bomb) {
        if (Person* const punk = person(p.partner())) {
            r.add_victim();
            punk->stop_motion();
            punk->set_state(GoingToExit);
            punk->set_job(Job::None);
        }
        p.set_state(Exploded);
        p.start_motion(p.is(Role::Graffiti) ? 2 : 3);
    }
}

// ---- vermin and the exterminator ------------------------------------------------------------------------------------------------
constexpr int kReachOfSpray = 60, kReachOfHunter = 80;      // pixels on the map
bool is_sprayed(Person& p) {
    if (!p.figure()) return false;
    Building& b = *p.pizzeria();
    for (int i = 0; i < b.visitors().count; ++i) {
        Person& v = *visitor(b, i);
        if (v.is(Role::Exterminator) && v.is(Spraying) && v.is_near(p, v.job() == Job::HuntVermin ? kReachOfHunter : kReachOfSpray)) return true;
    }
    return false;
}
Person* vermin_near(Person& exterminator, int32_t& direction) {
    if (!exterminator.figure()) return nullptr;
    Building& b = *exterminator.pizzeria();
    for (int i = 0; i < b.visitors().count; ++i) {
        Person& v = *visitor(b, i);
        if (!v.is_vermin() || v.is(DeadVermin) || !v.is_near(exterminator, kReachOfSpray)) continue;
        direction = exterminator.direction_to(v);
        return &v;
    }
    return nullptr;
}
void spray_all_near(Person& exterminator) {
    if (!exterminator.figure()) return;
    LocalList reached;
    Building& b = *exterminator.pizzeria();
    for (int i = 0; i < b.visitors().count; ++i) {
        Person& v = *visitor(b, i);
        if (v.is_vermin() && !v.is(DeadVermin) && v.is_near(exterminator, kReachOfSpray)) reached.add(&v);
    }
    for (int i = 0; i < reached.count; ++i) reached.at<Person>(i)->set_state(Sprayed);
}
bool dies_of_poison(Person& p) {
    constexpr int32_t kPoison = 20, kPoisonOfCockroach = 7; // percent of its health at every step
    p.health() = std::max(p.health() - (p.is(Role::Cockroach) ? kPoisonOfCockroach : kPoison), 0);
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
    Node* const n = p.map()->random_floor(false, false, false);
    if (!n) return;
    p.walk_to(n);
    p.set_state(Fleeing);
}
bool run_somewhere(Person& p) {
    Node* const n = p.map()->random_floor(false, false, false);
    if (!n) return false;
    p.walk_to(n);
    p.set_state(GoingToWork);
    return true;
}
void rat_or_cockroach(Person& p, Restaurant& r) {
    const bool moving = p.is_moving();
    if (p.is(DeadVermin)) return;
    if (!moving) switch (p.state()) {
    case GoingToWork: {
        const bool rat = p.is(Role::Rat);
        const int32_t gnaw = p.goal() + (rat ? motion::kRatGnaws : motion::kCockroachGnaws);
        play(r, rat ? Noise::Rat : Noise::Cockroach);
        p.set_state(Gnawing);
        p.pause_for(kGnawing);
        p.start_motion(gnaw);
        return disgust_guests(p, r);
    }
    case Arrived: run_somewhere(p); return;
    case Sprayed: case Fleeing: return suffer(p);
    default: return;
    }
    switch (p.state()) {
    case GoingToWork: p.goal() = p.motion(); return;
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
    Furniture* const f = r.furniture_on(p.target());
    if (!f || (!last && f->condition() <= 0)) return false;
    if (f->condition() > kBite) {
        f->set_condition(uint8_t(f->condition() - kBite));
        return true;
    }
    f->set_condition(0);
    r.lose_chair(*f);
    if (last) play(r, (f->kind() == FurnitureType::kChair) ? Noise::SeatBreaks : Noise::ThingBreaks);
    f->break_down(r);
    return true;
}
void woodworm(Person& p, Restaurant& r) {
    const bool moving = p.is_moving();
    if (p.is(DeadVermin)) return;
    if (!moving) switch (p.state()) {
    case GoingToWork:
        if (p.job() == Job::Wander) return p.set_state(Arrived);
        if (p.job() != Job::EatFurniture) return;
        p.set_state(EatingFurniture);
        p.pause_for(kEating);
        p.start_motion(p.goal());
        return play(r, Noise::Gnawing);
    case Arrived:
        if (const auto s = furniture_to_destroy(*p.map(), p, r); s.node) {
            p.goal() = kTurnTo[s.direction] + kStrikeThing;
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
    Person* const prey = r.nearest_vermin(p);
    if (!prey) return begins ? p.set_state(GoingToExit) : void();
    p.target() = prey->id();
    int32_t direction = 0;
    Node* const n = place_beside(p, prey->id(), direction);
    if (begins) n ? void(p.start_work_at(n)) : p.set_state(GoingToExit);
    else if (n) p.walk_to(n);
}
void exterminator(Person& p, Restaurant& r) {
    constexpr int32_t kSpray = 0x10;
    if (!p.is_moving()) switch (p.state()) {
    case Deciding:
        if (p.job() == Job::HuntVermin) {
            if (r.count_vermin() > 0) hunt(p, r, true);
            else p.set_state(GoingToExit);
        } else if (!start_work_somewhere(p)) p.set_state(GoingToExit);
        return;
    case GoingToExit: return go_to_exit(p);
    case AtExit:
        p.set_job(Job::None);
        return p.leave_restaurant();
    case GoingToWork:
        p.start_motion(p.goal() + 8);
        p.set_state(LookingForVermin);
        return p.pause_for(1);
    case Spraying:
        p.start_motion(p.goal() + kSpray);
        play(r, Noise::Spraying);
        return spray_all_near(p);
    case DoneSpraying: return p.set_state(Deciding);
    default: return p.halt_and_leave();
    }
    int32_t direction = 0;
    switch (p.state()) {
    case GoingToWork:
        if (p.leave_if_told()) return;
        if (!r.count_vermin()) {
            p.stop_motion();
            p.set_state(GoingToExit);
            if (&r == game().shown_restaurant().get()) {
                window_ports().sound().say(int32_t(Role::Exterminator), sentence::kAllDone, true);
            }
            return;
        }
        p.goal() = p.motion();
        if (vermin_near(p, direction)) {
            p.goal() = direction;
            p.stop_walking();
            p.set_state(Spraying);
        } else if (p.job() == Job::HuntVermin) hunt(p, r, false);
        return;
    case Spraying:
        if (!vermin_near(p, direction)) {
            p.set_state(DoneSpraying);
            p.start_last_part(p.goal() + kSpray);
        } else if (p.goal() != direction) {
            p.goal() = direction;
            p.start_motion(direction + kSpray);
        }
        return;
    case LookingForVermin:
        if (vermin_near(p, direction)) {
            p.goal() = direction;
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
    if (!r.count_suspects(p.job())) {
        p.target() = r.choose_full_stock();
        Node* const n = r.beside_stock(r.stock(p.target()));
        if (!n) return nothing_to_do_here(p);
        if (!p.walk_to(n)) return p.set_state(GoingToExit);
    } else {
        Node* const n = p.map()->random_floor(false, false, false);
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
    Map& map = *p.map();
    const auto any_place = [&] { return random().in_range(1, 100) < 5 ? map.random_place(Map::Place::Outside) : map.random_floor(false, false, false); };
    const auto work_at = [&](Node* n) { n ? void(p.start_work_at(n)) : nothing_to_do_here(p); };
    switch (p.job()) {
    case Job::None:
        if (!p.is(Role::Guard)) return p.halt_and_leave();
        return p.set_job(Job::Protect);
    case Job::Abduct:
        if (Node* const n = map.random_place(Map::Place::Outside)) {
            p.walk_to(n);
            p.set_state(GoingToWork);
        } else p.set_state(GoingToExit);
        return;
    case Job::SmashFurniture: {
        if (p.leave_if_told()) return;
        const auto s = furniture_to_destroy(map, p, r);
        if (!s.node) return nothing_to_do_here(p);
        if (!p.start_work_at(s.node)) return;
        p.target() = s.tile;
        p.goal() = kTurnTo[s.direction] + kStrikeThing;
        return;
    }
    case Job::CollectProtectionMoney: // the first place that is chosen does not count
        any_place();
        return work_at(map.random_floor(false, false, false));
    case Job::FrightenGuests: case Job::DemandProtectionMoney:
        map.random_floor(false, false, false);
        return work_at(map.random_floor(false, false, false));
    case Job::Protect:
        start_over(p);
        return work_at(any_place());
    case Job::RaidGangsters: case Job::RaidAll: case Job::RaidStockroom: {
        const bool stockroom = p.job() == Job::RaidStockroom;
        if (!r.count_suspects(p.job()) && (!stockroom || !r.stock_level())) {
            look_around(p, NothingFound);
            return lead_away_prisoners(p);
        }
        start_over(p);
        return stockroom ? search_store_room(p, r) : work_at(map.random_floor(false, false, false));
    }
    case Job::BeatUp: {
        if (p.leave_if_told()) return;
        int32_t direction = 0;
        Node* const n = victim_here(p, r) ? place_beside(p, p.victim(), direction) : nullptr;
        if (!n) return nothing_to_do_here(p);
        p.walk_to(n);
        if (p.start_work_at(n)) p.goal() = kTurnTo[direction] + kStrikeThing;
        return;
    }
    default: return p.halt_and_leave();
    }
}
void begin_work(Person& p, Restaurant& r) {
    constexpr int32_t kStandArmed = 0x18;
    const auto stand = [&](State s, int seconds) {
        p.start_motion(p.gait() + kStandArmed);
        p.set_state(s);
        p.pause_for(seconds);
    };
    switch (p.job()) {
    case Job::None: case Job::Protect:
        p.start_motion(p.goal() + kStandArmed);
        p.set_state(OnGuard);
        return p.pause_for(1);
    case Job::Abduct: return abduct(p, r) ? p.set_state(GoingToExit) : stand(Working, kAbducting);
    case Job::SmashFurniture: {
        Furniture* const f = r.furniture_on(p.target());
        if (!f || f->condition() < 1) return p.set_state(Deciding);
        p.start_motion(p.goal());
        return p.set_state(Smashing);
    }
    case Job::FrightenGuests: {
        if (r.count_guards()) return p.set_state(Deciding);
        constexpr uint32_t kDirections = 8;
        const int32_t threaten = int32_t(random().in_range(motion::kShootsPistol, motion::kShootsPistol + kDirections - 1)) + p.gait();
        p.set_state(Threatening);
        return p.start_motion(threaten);
    }
    case Job::DemandProtectionMoney: case Job::CollectProtectionMoney: return stand(InWait, 1);
    case Job::RaidStockroom:
        if (!r.count_suspects(p.job()) && p.target() != -1) r.throw_away(p.target());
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
        e.set_base_health(std::max(e.base_health() / 2, 1));
        p.start_motion(strike_motion(p, *v));
        return p.set_state(Beating);
    }
    default: return p.halt_and_leave();
    }
}
void smash(Person& p, Restaurant& r) {
    if (p.leave_if_told()) return;
    r.frighten_guests(Bubble::Frightened);
    const int force = game().company_or_none(p.hired_by())->trait(Role::Thug, Trait::Success);
    if (Furniture* const f = r.furniture_on(p.target())) {
        if (f->condition() > force) {
            f->set_condition(uint8_t(f->condition() - force));
            p.start_motion(p.goal());
            return play(r, Noise::Smashing);
        }
        const bool seat = (f->kind() == FurnitureType::kChair);
        f->set_condition(0);
        r.lose_chair(*f);
        f->break_down(r);
        play(r, seat ? Noise::SeatBreaks : Noise::ThingBreaks);
    }
    p.set_state(Deciding);
}
void decide_after_raid(Person& p, Restaurant& r) {
    const Job j = p.job();
    if (j != Job::RaidGangsters && j != Job::RaidAll && j != Job::RaidStockroom) return p.halt_and_leave();
    if (!r.count_suspects(j) && (j != Job::RaidStockroom || !r.stock_level())) {
        p.set_state(GoingToExit);
        return lead_away_prisoners(p);
    }
    start_over(p);
    if (j == Job::RaidStockroom) return search_store_room(p, r);
    Node* const n = p.map()->random_floor(false, false, false);
    if (!n) return nothing_to_do_here(p);
    p.walk_to(n);
    p.set_state(GoingToWork);
}
void armed_person_stands(Person& p, Restaurant& r) {
    const bool watchful = p.is(Role::Policeman) || p.is(Role::Guard) || p.is(Role::Gangster);
    switch (p.state()) {
    case Deciding: return choose_place(p, r);
    case GoingToExit: return go_to_exit(p);
    case AtExit:
        if (p.hired_by() == game().own_player_company()) game().missions().check(Mission::WinShooting, p.id());
        p.leave_restaurant();
        return p.set_job(Job::None);
    case GoingToWork: return begin_work(p, r);
    case Threatening:
        r.frighten_guests(Bubble::Frightened);
        return nothing_to_do_here(p);
    case Smashing: return smash(p, r);
    case Pursuing:
        if (watchful && !watch(p, r)) p.set_state(FightOver);
        return;
    case Caught:
        if (p.is(Role::Thug)) raise_hands(p, motion::kThugRaisesHands);
        return;
    case Fighting:
        if (!p.leave_if_told()) fight(p, r);
        return;
    case FightOver: return p.set_state(p.is(Role::Policeman) ? PoliceDeciding : Deciding);
    case NothingFound: return p.set_state(GoingToExit);
    case PoliceDeciding: return decide_after_raid(p, r);
    case Surrendered: return p.start_motion(p.goal() + motion::kThugRaisesHands);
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
            p.goal() = kTurnTo[direction] + kStrikeThing;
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
        p.goal() = p.motion();
        watch(p, r);
        return;
    case Role::Gangster:
        if (p.job() == Job::CollectProtectionMoney) return;
        if (p.job() == Job::Abduct) {
            p.goal() = p.motion();
            if (!abduct(p, r)) return;
            p.stop_walking();
            return p.set_state(GoingToExit);
        }
        if (p.job() == Job::DemandProtectionMoney) {
            p.goal() = p.motion();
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
        if (p.job() == Job::DemandProtectionMoney) keep_watch(p, r, Deciding);
        else if (p.job() == Job::CollectProtectionMoney && p.pause_over()) finish(p, Deciding);
        return;
    case BeingSearched: return searched_by_guard(p);
    case Fighting:
        if (!p.leave_if_told()) fight(p, r);
        return;
    case FightOver:
        p.stop_walking();
        return p.set_state(p.is(Role::Policeman) ? PoliceDeciding : Deciding);
    case LedAway: return be_led_away(p, motion::kThugInHandcuffs);
    default: return;
    }
}
void armed_person(Person& p, Restaurant& r) {
    const bool moving = p.is_moving();
    if ((p.is(Role::Gangster) && p.job() == Job::FrightenGuests) || p.is(Role::Thug)) game().played_city().raid_for_gangsters(r);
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
    case Role::Graffiti: case Role::Graffiti2: case Role::StinkBomb: case Role::Bomb: return bomb(p, *r);
    default: return guest(p, *r);
    }
}
} // namespace pc2::sim
