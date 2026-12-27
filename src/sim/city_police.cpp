// The police: stations, squads, raids and donations.
#include <algorithm>
#include <cstring>
#include <numeric>
#include "sim/city.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/game.h"
#include "sim/game_people.h"
#include "sim/items.h"
#include "sim/lock.h"
#include "sim/new_list.h"
#include "sim/original_sort.h"
#include "sim/restaurant.h"
#include "sim/sound.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
constexpr int32_t kStationCost = 1000;      // that donations must cover, a day
int32_t donations(City& c) { return std::accumulate(c.police_donations(), c.police_donations() + City::kCompanies, 0); }
}

void City::set_police_donation(int32_t company, int32_t amount) {
    police_donations()[company] = amount;
    open_stations(nullptr);
}
void City::pay_police_donations() {
    for (int i = 0; i < kCompanies; ++i) {
        Company* const c = game().company_or_none(i);
        if (c && police_donations()[i] && !c->pay(Expense::PoliceDonation, float(police_donations()[i]), true, kAll)) set_police_donation(i, 0);
    }
}
void City::station_built(int32_t number) { squads()[number].has_station = 1; }
void City::open_stations(Building* newest) {
    const int32_t open = donations(*this) / kStationCost;
    if (!open && newest) newest->next_sprite() = newest->sprite_from(building_sprite::kPoliceClosed);
    const WorkList stations(buildings_of(BuildingType::Police, nullptr, false));
    // The oldest ones open first.
    constexpr int32_t kLast = 999;
    int32_t number[kSquads], order[kSquads];
    std::ranges::fill(number, kLast);
    std::ranges::iota(order, 0);
    for (int32_t i = 0; i < stations->count; ++i) number[i] = stations->at<Building>(i)->station();
    original_sort(std::span<int32_t>(order), [&](int32_t a, int32_t b) { return number[a] == number[b] ? 0 : number[a] < number[b] ? -1 : 1; });
    for (int32_t i = 0; i < stations->count; ++i) {
        Building& b = *stations->at<Building>(order[i]);
        b.change_to(BuildingType::Police, b.sprite_from(i < open ? building_sprite::kPolice : building_sprite::kPoliceClosed));
    }
}
int32_t City::police_strength(int32_t& light, int32_t& medium, int32_t& heavy) {
    if (!police_stations()) return 0;
    const int32_t money = std::max(0, donations(*this) - police_stations() * kStationCost) / police_stations();
    const int32_t companies = game().company_count();
    int32_t reputation = 0;
    for (int32_t i = 0; i < companies; ++i) if (Company* const c = game().company_or_none(i)) reputation += c->reputation();
    const int32_t crime = 100 - reputation / companies; // the original crashes when one of the first numbers has no company any more
    constexpr int32_t kMostOfficers = 10, kPerOfficer = 1'000, kMediumWeapon = 10'000, kHeavyWeapon = 15'000;    // money
    const int32_t officers = std::min(kMostOfficers, money / kPerOfficer + 1 + crime / 10);
    const int32_t equipment = money + crime * kMediumWeapon / 20;
    medium = equipment / kMediumWeapon;
    heavy = equipment / kHeavyWeapon;
    light = officers - heavy;
    if (light <= 0) { light = 0; heavy = officers; }
    light -= medium;
    if (light < 0) { medium += light; light = 0; }
    return officers;
}

int32_t City::police_share(int32_t company) {
    constexpr int32_t kFullShare = 101;                         // so that nobody is without a share
    int32_t all = 0;
    for (int i = 0; i < kCompanies; ++i) if (game().company_or_none(i)) all += kFullShare - police_attention()[i];
    return (kFullShare - police_attention()[company]) * 100 / all;
}
int32_t City::police_attention_now(int32_t company) {
    Company& c = *game().company_or_none(company);
    const int32_t criminals = c.available(int32_t(Role::Thug)) + c.available(int32_t(Role::Gangster));
    return std::clamp(police_attention()[company] + game().player_of(c).talent(Talent::Politician) * 3 - criminals, 0, 100);
}

bool City::start_raid(Restaurant& r, Job job) {
    PoliceSquad* const end = squads() + kSquads;
    if (std::any_of(squads(), end, [&](const PoliceSquad& s) { return s.has_station && s.restaurant == r.number(); })) return false;
    PoliceSquad* const squad = std::find_if(squads(), end, [](const PoliceSquad& s) { return s.has_station && s.state == PoliceSquad::kNone; });
    if (squad == end) return false;
    squad->state = PoliceSquad::kActive;
    squad->restaurant = r.number();
    int32_t light, medium, heavy;
    squad->officers = police_strength(light, medium, heavy);
    squad->unused_14 = 0;
    squad->returned = squad->killed = 0;
    const int32_t number = int32_t(squad - squads());
    const WorkList stations(buildings_of(BuildingType::Police, nullptr, false));
    Building* station = nullptr;
    for (Building* b : items<Building>(*stations)) {
        station = b;
        if (b->station() == number) break;
    }
    send_police(job, *station, *r.building(), number);
    if (job == Job::RaidGangsters) window_ports().sound().play_siren();
    return true;
}
void City::raid_for_gangsters(Restaurant& r) { start_raid(r, Job::RaidGangsters); }
void City::raid_stockroom(Restaurant& r) { start_raid(r, Job::RaidStockroom); }
bool City::raid(Restaurant& r) { return start_raid(r, Job::RaidAll); }
void City::end_raid(RaidResult, int32_t squad) {
    PoliceSquad& s = squads()[squad];
    s.state = s.restaurant = s.officers = PoliceSquad::kNone;
    s.unused_14 = 0;
    s.returned = s.killed = 0;
    // When the men came back, a raid on the stock room of the company with the least police_attention was meant to follow. It never
    // does: the original compares the counter of its loop with the end, which it has always reached.
}
void City::send_police(Job job, Building& station, Building& target, int32_t squad) {
    const Locked figures(game().figures_lock()), drawing(game().drawing_lock());
    int32_t with_weapon[3] = {};
    const int32_t officers = police_strength(with_weapon[0], with_weapon[1], with_weapon[2]);
    for (int32_t i = 1; i <= officers; ++i) {
        Person& p = new_person(Role::Policeman, number());
        std::strcpy(p.name(), "Police");
        p.assignment() = &target;
        p.squad() = squad;
        add_person(game(), p);
        p.appear_at(station, true);
        p.home() = &station;
        p.counter() = i; // they leave one after the other
        p.set_state(State::Arrived);
        p.set_job(job);
        for (int32_t w = 0; w < 3; ++w) {
            if (with_weapon[w] <= 0) continue;
            p.partner() = w + 1;
            --with_weapon[w];
            break;
        }
        p.take_weapon();
    }
}
} // namespace pc2::sim
