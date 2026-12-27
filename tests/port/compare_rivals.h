#pragma once
// Saved games in which the companies are in all kinds of trouble, for the comparisons of the computer players.
#include "compare_functions.h"
#include <random>
#include "port/port.h"
#include "port/rivals.h"
#include "sim/city_work_ports.h"
#include "sim/settings.h"
#include "sim/ad_campaign.h"
#include "sim/influence.h"
#include "sim/building.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/items.h"
#include "sim/recipe.h"
#include "sim/rival_ports.h"
#include "sim/rivals.h"
#include "sim/warehouse.h"

namespace pc2::live {
using sim::Company;
using sim::Person;
using sim::Restaurant;
inline guest::addr at(const void* p) { return guest::to_guest(p); }
template <class T> std::vector<T*> all(const sim::List& l) {
    std::vector<T*> out;
    for (T* o : sim::items<T>(l)) out.push_back(o);
    return out;
}
inline sim::Rivals& rivals() { return *sim::game().rivals(); }
inline std::vector<Company*> companies() {
    std::vector<Company*> out;
    for (int i = 0; i < sim::kCompanies; ++i) if (Company* c = sim::game().company(i).get()) out.push_back(c);
    return out;
}
inline std::vector<uint32_t> players() {
    std::vector<uint32_t> out;
    for (uint32_t i = 0; i < sim::Rivals::kPlayers; ++i) if (rivals().rival(int32_t(i)).exists()) out.push_back(i);
    return out;
}
inline std::vector<Restaurant*> restaurants() {
    std::vector<Restaurant*> out;
    for (Company* c : companies()) for (Restaurant* r : all<Restaurant>(c->restaurants())) out.push_back(r);
    return out;
}

class Dice {
public:
    explicit Dice(uint32_t seed) : engine_(seed) {}
    int32_t number(int32_t low, int32_t high) { return low + int32_t(engine_() % uint32_t(high - low + 1)); }
    bool one_in(int32_t n) { return number(1, n) == 1; }
    template <class T> T one_of(std::initializer_list<T> l) { return l.begin()[number(0, int32_t(l.size()) - 1)]; }
private:
    std::mt19937 engine_;
};

// People from the street work for the companies.
inline void hire_people(Dice& d) {
    using sim::Job, sim::Role;
    sim::Game& g = sim::game();
    const auto everybody = companies();
    const auto places = restaurants();
    sim::Building& house = *all<sim::Building>(g.played_city().buildings()).front();
    for (int32_t i = 0; i < g.people().count; ++i) {
        int32_t id = 0;
        auto* const p = sim::from_address<Person>(g.people().find(i, &id));
        if (!d.one_in(4) || p->role() > sim::Role::LastGuest) continue;
        p->role() = d.one_of({Role::Guard, Role::Gangster, Role::Thug, Role::Punk, Role::Gangster});
        p->job() = Job::None;
        p->health() = d.number(20, 100);
        p->condition() = sim::Condition(d.one_in(6) ? d.number(0, 6) : 0);
        p->hired_by() = p->partner() = -1;
        if (p->role() == Role::Punk || d.one_in(5)) continue;       // without work
        Company& c = *everybody[size_t(d.number(0, int32_t(everybody.size()) - 1))];
        p->hired_by() = c.number();
        const auto own = all<Restaurant>(c.restaurants());
        if (p->role() == Role::Guard && !own.empty() && !d.one_in(3)) {
            Restaurant& r = *own[size_t(d.number(0, int32_t(own.size()) - 1))];
            p->job() = Job::Protect;
            p->partner() = r.number();
            p->inside() = d.one_in(2);
        } else if (d.one_in(8)) p->job() = d.one_of({Job::Abduct, Job::FrightenGuests, Job::SmashFurniture});
        auto* const h = guest::ptr<sim::Henchman>(guest::alloc(sizeof(sim::Henchman)));
        *h = {id, p->role()};
        c.staff().add(h);
        // Only who is in a building waits for orders. At some hours nearly everybody is in the street.
        if (p->job() == Job::None && !p->inside() && d.one_in(2)) {
            if (!p->building()) p->building() = &house;
            p->building()->enter(*p);
            p->hidden() = 1;
        }
    }
}
inline void vary_companies(Dice& d) {
    using sim::Plan;
    sim::Game& g = sim::game();
    sim::City& city = g.played_city();
    auto& settings = const_cast<sim::GameSettings&>(sim::city_work_ports().settings());
    settings.difficulty = d.number(1, 3);
    settings.most_headquarters = d.one_of({6, 6, 3});
    g.clock().total_hours += uint32_t(d.number(0, 500));
    for (Company* c : companies()) {
        sim::Rival& r = rivals().rival_of(*c);
        const int32_t n = c->number();
        c->money() = d.one_of({-5'000., 0., 900., 6'000., 25'500.5, 60'000., 140'000., 450'000., 2'500'000.});
        r.cash() = int32_t(c->money());
        r.reserve() = d.one_of({0, 100, 900, 50'000});
        r.anger() = int16_t(d.number(0, 100));
        r.boldness() = int16_t(d.number(0, 27));
        r.next_annoyance() = int32_t(g.clock().total_hours) + d.number(-20, 10);
        r.menu_review() = int32_t(g.clock().total_hours) + d.number(-3, 3);
        if (d.one_in(3)) r.automatic() = c->automatic() = uint16_t(d.one_of({0, 0xff, 0x1ff, 0x10}));
        city.headquarters_level()[n] = c->headquarters() ? d.number(0, 6) : 0;     // without a building the original crashes when it hires
        city.mayor_donations()[n] = uint32_t(d.number(0, 3) * 5'000);
        for (int32_t& percent : city.official_consent()[n]) percent = d.number(0, 100);
        c->guard_level() = d.number(1, 3); c->thug_level() = d.number(1, 3); c->gangster_level() = d.number(1, 3);
        for (int32_t i = 0; i < sim::kCompanies; ++i) {
            c->protects()[i] = g.company(i) && i != n && d.one_in(4);
            c->protection_price()[i] = d.one_in(2) ? 0 : d.number(0, 9'000);
        }
    }
}
inline void vary_restaurants(Dice& d) {
    const int32_t today = sim::game().quarter();
    for (Restaurant* r : restaurants()) {
        r->warnings() = d.one_in(3) ? 0 : d.number(0, 0x3f);
        if (d.one_in(8)) r->pending_change() = d.number(1, 6);
        if (d.one_in(8)) r->building()->hours_of_work() = d.number(1, 20);
        r->margin_percent() = d.number(30, 170);
        r->margin_fixed() = d.number(0, 99);
        r->menu_rated() = 0;
        r->opened_on() = std::max(0, today - d.number(0, 6));
        r->style() = d.number(0, 4);
        r->music() = d.number(-1, 8);
        r->rent() = d.number(0, 900);
        r->computer_plans() = d.number(0, 0x3f);
        r->least_condition() = d.number(0, 100);
        if (d.one_in(4)) r->own_pizza() = nullptr;
        if (d.one_in(3)) for (int32_t i = 0; i < r->building()->visitors().count; ++i)
            if (Person* const p = sim::game().person(int32_t(r->building()->visitors().find(i))); p && p->role() <= sim::Role::LastGuest && d.one_in(3)) p->role() = d.one_of({sim::Role::Rat, sim::Role::Cockroach, sim::Role::Woodworm});
        if (sim::Influence* const i = r->building()->influence().get()) i->base() = d.one_of({100, 150, 500});
        const bool whole_day = !d.one_in(4);
        for (sim::SlotReport& s : std::span(r->reports(), sim::kSlots)) {
            s.pressure = d.number(-300, 300);
            s.guests = 0;
            for (int16_t& n : s.guests_by_type) s.guests = int16_t(s.guests + (n = int16_t(d.one_in(2) ? d.number(0, 12) : 0)));
            for (int16_t* n : {&s.waited_too_long, &s.sold_out, &s.no_seat, &s.closed, &s.no_menu}) *n = int16_t(d.one_in(2) ? 0 : d.number(0, 9));
            for (int16_t& n : s.present) n = int16_t(d.number(0, 40));
            for (int i = 0; i < 4; ++i) s.idle[i] = int16_t(d.number(0, s.present[i]));
            s.steps = int16_t(d.number(1, 40));
            s.complete = whole_day || d.one_in(2);
        }
    }
}
// Advertising for every company, and plans that wait.
inline void vary_plans(Dice& d) {
    using sim::Plan;
    for (Company* c : companies()) {
        const auto own = all<Restaurant>(c->restaurants());
        for (const int32_t kind : {1, 2}) {
            auto* const a = guest::ptr<sim::AdCampaign>(guest::alloc(sim::AdCampaign::kBytes));
            a->create();
            a->set_kind(sim::AdCampaign::Kind(kind));
            a->restaurant() = own.empty() ? 0 : own[0]->number();
            a->slogan() = d.number(0, 12);
            a->praises() = d.number(0, 15);
            a->daily_cost() = d.number(0, 9'000);
            a->running() = d.one_in(2);
            if (kind == 1 || !own.empty()) c->campaigns().add(a);
        }
        if (own.empty()) continue;
        sim::Rival& r = rivals().rival_of(*c);
        for (int i = 0; i < sim::Rival::kIntentions; ++i) if (d.one_in(3))
            r.intentions()[i] = {own[size_t(d.number(0, int32_t(own.size()) - 1))]->number(), 0, uint16_t(c->player()), int16_t(d.number(0, 5)), Plan(d.number(5, 14))};
    }
}
inline void vary(uint32_t seed) {
    Dice d(seed);
    hire_people(d);
    vary_companies(d);
    vary_restaurants(d);
    vary_plans(d);
    if (d.one_in(2)) rivals().thread() = sim::host().thread_id();   // some functions behave differently on the players' own thread
    sim::host().random_state() = seed * 7'919;
}

// What the native maps and restaurants do differently, not the computer players:
//  - maps read files through game memory of their own; the original does that on its stack;
//  - two counters each: how often the locks of the lists and of the heap were taken. To rate the menu the original asks for every
//    pizza's price rating twice, and each time that makes and deletes lists. See RestaurantCompare::kRatesMenu;
//  - what the comparison functions of cities and companies use while the original sorts, at 0x57df98, 0x57dfb8 and 0x57dfc0:
//    native code sorts without them.
inline CompareOptions with_native_neighbours() {
    port::MapPorts& m = port::map_ports();
    return {.ignore = {{m.scratch(), m.kScratchBytes}, {m.stream_buffer(), 1u << 16}, {0x579b04, 8}, {0x585798, 8}, {0x57df98, 20}, {0x57dfb8, 4}, {0x57dfc0, 28}}, .timeout_ms = 60'000};
}
inline bool has_effect(const std::vector<Step>& steps, const std::function<void()>& prepare) {
    const guest::addr results = guest::alloc(8 * steps.size() + 8);
    const GameStandsStill lock;
    const Comparison c = live::compare([&] {
        GameStandsStill::forget_other_threads();
        prepare();
        for (size_t i = 0; i < steps.size(); ++i) FunctionTest::run(steps[i], guest::ptr<uint32_t>(results + uint32_t(8 * i)));
        return 0u;
    }, [&] { GameStandsStill::forget_other_threads(); prepare(); return 0u; }, {.ignore = {}, .timeout_ms = 60'000});
    guest::free(results);
    return c.outcome == Comparison::Outcome::Different;
}

class RivalsCompare : public Compare {
protected:
    void on(const std::string& save, const std::function<void(FunctionTest&)>& work) {
        const Installed native([] { port::install_recipes(); port::install_restaurant(); port::install_city(); port::install_rivals_ports(); install_all(port::rivals_functions()); });
        ASSERT_NO_FATAL_FAILURE(load(save));
        on_guest([&] {
            port::map_ports();                          // allocates that memory now, in both copies
            FunctionTest test(native, port::rivals_functions());
            work(test);
        });
    }
};
} // namespace pc2::live
