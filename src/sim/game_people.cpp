#include "sim/game_people.h"
#include <algorithm>
#include <numeric>
#include <span>
#include "sim/building.h"
#include "sim/city.h"
#include "sim/game.h"
#include "sim/gui_window.h"
#include "sim/new_list.h"
#include "sim/original_sort.h"
#include "sim/random.h"
#include "sim/window_events.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {

template <class Do> void for_everybody(Game& g, Do act) {
    for (int32_t i = 0; i < g.people().count; ++i) act(*g.person(i));
}
void travel(Game& g, Person& p) {
    if (p.inside()) {
        p.sent_away() = 1;
        window_ports().set_job(p, Job::LeaveCity);
    } else {
        window_ports().go_to(p, int32_t(Errand::LeaveCity), g.played_city().random_building(BuildingType::TrainStation, nullptr, false));
        window_ports().set_bubble(p, 0xffff);
    }
}
} // namespace

void remove_person(Game& g, Person& p) {
    if (g.shown_person().get() == &p) {
        constexpr int32_t kPersonIsGone = 124;
        g.main_window()->notify(answer(kPersonIsGone), gui::Note::Answer);
        g.shown_person() = nullptr;
        g.person_was_chosen() = 1;
    }
    p.redraw();
    p.role() = Role::Resident;
    p.set_state(State::Travelling);
    p.hidden() = 1;
    p.inside() = 0;
    p.remove_figure();
}
int32_t add_person(Game& g, Person& p) {
    p.id() = g.people().add(&p);
    switch (p.role()) {
    case Role::Cleaner:
    case Role::Rat:
    case Role::Cockroach:
    case Role::Woodworm:
    case Role::FlyerBoy:
    case Role::Graffiti:
    case Role::Graffiti2:
    case Role::StinkBomb:
    case Role::Explosion:
    case Role::Bomb: break;
    default: window_ports().hide_in(p, p.home().get());
    }
    return p.id();
}
List* list_free_guests(Game& g) {
    List* const all = new_list();
    for_everybody(g, [all](Person& p) { if (p.is_guest() && p.job() == Job::None && p.errand() != Errand::LeaveCity) all->add(&p); });
    return all;
}

void replace_in_plans(Game& g, Building& gone) {
    City& city = g.played_city();
    for_everybody(g, [&](Person& p) {
        if (p.role() == Role::Explosion) return;
        if (p.home().get() == &gone) {
            Building* home = city.random_building(gone.type(), &gone, false);
            if (!home) home = city.random_building(BuildingType::Residence, nullptr, false);
            p.home() = home;
            for (int32_t zone = 0; zone < Person::kTimeZones; ++zone) if (p.plan(zone).get() == &gone) p.plan(zone) = home;
            return;
        }
        for (int32_t zone = 0; zone < Person::kTimeZones; ++zone) {
            if (p.plan(zone).get() != &gone) continue;
            if (Building* const other = city.random_building(gone.type(), &gone, false)) p.plan(zone) = other; // else he goes to the ruin
        }
    });
}
void send_visitors_away(Game& g, Building& closed) {
    constexpr int32_t kFollowPlan = 6;                      // Errand
    for_everybody(g, [&](Person& p) {
        if (p.role() == Role::Explosion || p.building().get() != &closed) return;
        Building* const next = p.plan(g.three_hours()).get();
        window_ports().go_to(p, kFollowPlan, next);
        p.aim() = next;
    });
}
void share_guests(Game& g, Building& opened) {
    List* const others = g.played_city().buildings_of(opened.next_type(), &opened, false);
    const uint32_t every = uint32_t(others->count) + 1;
    uint32_t left = random().in_range(1, every);
    for_everybody(g, [&](Person& p) {
        for (int32_t i = 0; i < others->count; ++i) {
            Building* const other = others->at<Building>(i);
            for (int32_t zone = 0; zone < Person::kTimeZones; ++zone) {
                if (p.plan(zone).get() != other || --left) continue;
                left = every;
                p.plan(zone) = &opened;
            }
        }
    });
    delete_list(others);
}

// Without a company: some guests, at random. With one: when the change is negative, those who visited it most; otherwise the ten who
// visited it least, whatever the number is, and there must be so many.
void send_travelling(Game& g, int32_t guests, int32_t company, int32_t change) {
    constexpr int32_t kLeastFaithful = 10;
    List& all = *list_free_guests(g);
    auto* const places = static_cast<int32_t*>(host().allocate(uint32_t(all.count) * sizeof(int32_t)));
    const std::span order(places, size_t(all.count));
    std::iota(order.begin(), order.end(), 0);
    guests = std::min(guests, all.count);
    const auto guest = [&all](int32_t i) -> Person& { return *all.at<Person>(i); };
    const auto larger_first = [](auto a, auto b) { return a == b ? 0 : a < b ? 1 : -1; };
    if (company == -1) original_sort(order, [&](int32_t, int32_t) {
        const uint32_t a = random().in_range(0, 100), b = random().in_range(0, 100);
        return larger_first(a, b);
    });
    else original_sort(order, [&](int32_t a, int32_t b) { return larger_first(guest(a).visits(company), guest(b).visits(company)); });
    if (company == -1 || change < 0) for (int32_t i = 0; i < guests; ++i) travel(g, guest(order[size_t(i)]));
    else for (int32_t i = 1; i <= kLeastFaithful; ++i) travel(g, guest(order[size_t(all.count - i)]));
    host().release(places);
    delete_list(&all);
}

void change_opinions(Game& g, int32_t company, int32_t percent, int32_t guest_group) {
    // A mistake of the original: a guest of another group does not keep his opinion but takes over that of the last one who was changed.
    int32_t opinion = company;
    for_everybody(g, [&](Person& p) {
        if (!p.has_plan()) return;
        if (guest_group == -1 || p.guest_group() == guest_group) opinion = p.opinion(company);
        opinion = (percent + 100) * opinion / 100;
        p.opinion(company) = opinion;
    });
}

void give_up_job_at(Person& p, Building* place, bool everybody) {
    if (p.is_dead() || (!everybody && (p.job() == Job::DemandProtectionMoney || p.job() == Job::CollectProtectionMoney)) || p.whereabouts() != place) return;
    window_ports().give_up_job(p);
    if (p.inside()) p.sent_away() = 1;
}
void give_up_jobs_at(Game& g, Building* place, bool everybody, Person* except) {
    for_everybody(g, [&](Person& p) {
        if (&p == except) return;
        switch (p.role()) {
        case Role::Gangster:
        case Role::Thug: give_up_job_at(p, place, everybody); break;
        case Role::Policeman:
        case Role::Punk:
        case Role::Guard:
        case Role::Courier: if (everybody) give_up_job_at(p, place, true); break;
        default: break;
        }
    });
}

int32_t count_planned_visits(Game& g, Building& place, int32_t (&visits)[Person::kTimeZones][kGuestGroups]) {
    std::ranges::fill(std::span(&visits[0][0], sizeof visits / sizeof(int32_t)), 0);
    int32_t all = 0;
    for_everybody(g, [&](Person& p) {
        if (!p.is_guest()) return;
        for (int32_t zone = 0; zone < Person::kTimeZones; ++zone) {
            if (p.plan(zone).get() != &place) continue;
            ++visits[zone][int32_t(p.role())];
            ++all;
        }
    });
    return all;
}
int32_t share_of_visits(Game& g, int32_t guest_group, int32_t company) {
    int32_t visits[kCompanies] = {};
    for_everybody(g, [&](Person& p) {
        if (guest_group == -1 ? p.is_guest() : int32_t(p.role()) == guest_group) for (int32_t c = 0; c < kCompanies; ++c) visits[c] += p.visits(c);
    });
    const int32_t all = std::accumulate(visits, visits + kCompanies, 0);
    return all && visits[company] ? visits[company] * 100 / all : 0;
}
} // namespace pc2::sim
