// How computer players hire, dismiss and place staff and guards.
#include <algorithm>
#include <iterator>
#include "sim/building.h"
#include "sim/settings.h"
#include "sim/city_work_ports.h"
#include "sim/company.h"
#include "sim/fights.h"
#include "sim/game.h"
#include "sim/game_queries.h"
#include "sim/local_list.h"
#include "sim/person.h"
#include "sim/rival_mind_state.h"
#include "sim/rival_news.h"
#include "sim/rivals.h"
#include "sim/rounding.h"
#include "sim/visits.h"
#include "sim/window_events.h"

namespace pc2::sim {
namespace {
constexpr int kShiftSlots = 3;
constexpr int slot_of_day(int i) { return i & (kSlots - 1); }
constexpr int32_t number(Profession p) { return int32_t(p); }

// Guests that one more employee takes care of, in each slot of his shift.
constexpr int32_t kServed = 6;
void serve(int32_t (&demand)[kSlots], int first_slot) {
    for (int i = 0; i < kShiftSlots; ++i) demand[slot_of_day(first_slot + i)] -= kServed;
}
} // namespace

// The best ten of a profession in the restaurant's city, best first. The rest of the table is 0.
void Rivals::find_applicants(Restaurant& r, Candidate (&best)[kCandidates], int32_t profession) {
    std::fill(std::begin(best), std::end(best), Candidate{});
    City* const city = game().cities().at<City>(r.city());
    if (r.company() == -1 || !city) return;
    const int32_t count = city->count_applicants(Profession::Any);
    for (int32_t i = 0; i < count; ++i) {
        int32_t id;
        Employee* const e = from_address<Applicant>(city->applicants().find(i, &id))->employee.get();
        if (!e || number(e->profession()) != profession) continue;
        Person& p = *e->person();
        if (p.condition() == Condition::Unavailable || p.inside()) continue;
        const int32_t ability = e->ability();
        // From the end: an equal one stands behind those who came first. Nobody replaces the first place's better one.
        int at = kCandidates;
        while (at > 0 && ability > best[at - 1].ability) --at;
        if (at == kCandidates) continue;
        std::copy_backward(best + at, best + kCandidates - 1, best + kCandidates);
        best[at] = {r.city(), id, ability};
    }
}
Shift* Rivals::hire_best(Restaurant& r, int32_t profession) {
    City& city = game().played_city();
    Candidate best[kCandidates];
    find_applicants(r, best, profession);
    Applicant* found = nullptr;
    for (const Candidate& c : best) {
        if (!c.ability) continue;
        found = city.applicants().at<Applicant>(c.applicant);
        if (found && city.remove_applicant(found->employee.get())) break;
        found = nullptr;
    }
    if (!found) {
        found = city.add_new_applicant(Profession(profession));
        city.remove_applicant(found->employee.get());
    }
    Shift& shift = reinterpret_cast<Shift&>(*found);
    r.hire(&shift, uint32_t(profession), 0);
    return &shift;
}
void Rivals::dismiss_all(Restaurant& r) {
    for (int32_t i = r.staff().count; i-- > 0;)
        if (Shift* const s = r.staff().at<Shift>(i); s->employee) r.dismiss(s, false);
}

// A team that lacks cooks, or both waiters and errand boys, is replaced as a whole.
Outcome Rivals::improve_staff(Restaurant& r) {
    const int32_t all = r.staff().count, cooks = r.count_staff(uint32_t(number(Profession::Cook)));
    const int32_t others = r.count_staff(uint32_t(number(Profession::ErrandBoy))) + r.count_staff(uint32_t(number(Profession::Waiter)));
    const bool useless = (!cooks || !others) && all > 0;
    if (useless) dismiss_all(r);
    if (useless || !all) plan_shifts(r, nullptr);
    set_prices(r);
    return Outcome::Done;
}

namespace {
// When a restaurant works, and how many guests come.
struct Hours {
    bool open[kSlots]{};
    int32_t guests[kSlots]{};
    int closed() const { return int(std::count(std::begin(open), std::end(open), false)); }
    bool is_open(int i) const { return open[slot_of_day(i)]; }
    bool shift_fits(int first) const { return is_open(first) && is_open(first + 1) && is_open(first + 2); }
};
Hours usual_hours(int32_t size) {
    constexpr int32_t kUsual = 10, kQuiet = 5;
    Hours h;
    if (size >= 0 && size <= 2) std::fill(h.open + 3, h.open + kSlots, true);
    if (size == 1 || size == 2) h.open[2] = true;
    for (int i = 0; i < kSlots; ++i) if (h.open[i]) h.guests[i] = kUsual;
    h.guests[7] = kQuiet;
    h.guests[h.open[2] ? 2 : 3] = kQuiet;
    return h;
}
Hours hours_for(const SlotReport* reports) {
    constexpr int32_t kWorthwhile = 5, kSome = 2;
    Hours h;
    for (int i = 0; i < kSlots; ++i) {
        h.guests[i] = (reports[slot_of_day(i - 1)].guests >> 1) + reports[i].guests;
        h.open[i] = h.guests[i] > kWorthwhile;
    }
    // Nobody works less than three slots: a shorter time is extended to the busier side, or given up.
    for (int before = 0; before < kSlots; ++before) {
        const auto open = [&](int i) -> bool& { return h.open[slot_of_day(before + i)]; };
        const auto guests = [&](int i) { return h.guests[slot_of_day(before + i)]; };
        if (open(0) || !open(1)) continue;
        if (!open(2)) {
            if (open(3) && guests(2) > kSome) open(2) = true;
            else if (open(-1) && guests(0) > kSome) open(0) = true;
            else open(1) = false;
        } else if (!open(3)) {
            if (guests(3) > guests(0)) open(3) = true;
            else open(0) = true;
        }
    }
    return h;
}
// Two slots a day are for sleeping: the quietest one and the one beside it.
void close_for_the_night(Hours& h) {
    const int closed = h.closed();
    if (closed >= 2) return;
    const int quietest = int(std::ranges::min_element(h.guests) - h.guests);
    h.open[quietest] = false;
    if (closed) return;
    const int before = slot_of_day(quietest - 1), after = slot_of_day(quietest + 1);
    h.open[h.open[after] < h.open[before] ? after : before] = false;
}

// How many more of a profession are needed, -1 .. 2; judged by yesterday.
int32_t missing_staff(Restaurant& r, const SlotReport* reports, Profession profession) {
    constexpr int16_t kEnoughSteps = 50;
    int32_t sum = 0;
    const auto idle = [&](const SlotReport& s) { return s.steps > kEnoughSteps ? s.idle[int(profession)] / s.steps : 0; };
    for (int i = 0; i < kSlots; ++i) {
        const SlotReport& s = reports[i];
        switch (profession) {
        case Profession::Cook: sum += (s.closed >> 2) - idle(s); break;
        case Profession::Waiter: sum += (s.waited_too_long >> 2) - idle(s); break;
        case Profession::ErrandBoy: {           // two for each waiter, and at least two. Only the last slot counts
            const int32_t errand_boys = r.count_staff(uint32_t(number(Profession::ErrandBoy)));
            sum = r.count_staff(uint32_t(number(Profession::Waiter))) * 2 - errand_boys - idle(s);
            sum = std::max(sum, 2 - errand_boys);
            break;
        }
        default: break;
        }
    }
    return sum > 3 ? 2 : sum > 1 ? 1 : sum < -1 ? -1 : 0;
}
int32_t first_staff(int32_t size, Profession profession) { return size + (profession == Profession::ErrandBoy ? 5 : 2); }
} // namespace

bool Rivals::plan_shifts(Restaurant& restaurant, SlotReport* reports) {
    LocalList free;                             // those of the profession who have no shift yet
    Hours hours;
    if (!reports) hours = usual_hours(restaurant.size());
    else {
        hours = hours_for(reports);
        if (hours.closed() == kSlots) {         // nobody comes
            Game& g = game();
            Company* const c = g.company_or_none(restaurant.company());
            if (!g.is_own(c) && !mind_decides(c->player())) { give_up(restaurant, false); return false; }
            hours.open[3] = hours.open[4] = hours.open[5] = true;
        } else close_for_the_night(hours);
    }
    int managers_slot = kShiftSlots;
    for (int i = 0; i < kSlots; ++i) if (hours.shift_fits(i)) { managers_slot = i; break; }

    bool changed = false;
    for (const Profession profession : {Profession::Cook, Profession::Waiter, Profession::ErrandBoy}) {
        for (int32_t i = 0, count = restaurant.staff().count; i < count; ++i) {
            Shift* const s = restaurant.staff().at<Shift>(i);
            const Profession his = s->employee->profession();
            if (his == profession) free.add(s);
            if (his == Profession::Manager) s->slot = managers_slot;
        }
        int32_t demand[kSlots];
        std::ranges::copy(hours.guests, demand);
        int32_t missing = reports ? missing_staff(restaurant, reports, profession) : first_staff(restaurant.size(), profession);

        const auto next = [&]() -> Shift& {
            Shift* s = free.at<Shift>(0);
            if (s) free.remove(0);
            else {
                s = hire_best(restaurant, number(profession));
                missing = std::max(missing - 1, 0);
                changed = true;
            }
            return *s;
        };
        const auto works_from = [&](Shift& s, int slot) { s.slot = slot; serve(demand, slot); };
        // Somebody for the beginning and the end of every opening time, and in the middle of a long one.
        for (int before = 0; before < kSlots; ++before) {
            if (hours.open[before] || !hours.is_open(before + 1)) continue;
            int length = 1;
            while (hours.is_open(before + 1 + length)) ++length;
            works_from(next(), slot_of_day(before + 1));
            if (length > 3) works_from(next(), slot_of_day(before + length - 2));
            if (length > 6) {
                Shift& s = next();
                const bool early = hours.guests[slot_of_day(before + 2)] > hours.guests[slot_of_day(before - 3)];
                works_from(s, slot_of_day(before + (early ? 2 : 3)));
            }
        }
        if (missing < 0 && free.count > 0) {
            restaurant.dismiss(free.at<Shift>(0), false);
            free.remove(0);
            changed = true;
        }
        for (; missing > 0; --missing) { changed = true; free.add(hire_best(restaurant, number(profession))); }
        // The others work where most guests are left.
        while (free.count > 0) {
            Shift& s = *free.at<Shift>(0);
            int best = -1;
            int32_t most = 0;
            for (int i = 0; i < kSlots; ++i) {
                if (!hours.shift_fits(i)) continue;
                const int32_t guests = demand[i] + demand[slot_of_day(i + 1)] + demand[slot_of_day(i + 2)];
                if (best < 0 || guests > most) { best = i; most = guests; }
            }
            if (best >= 0 && most > 0) works_from(s, best);
            else restaurant.dismiss(&s, false);
            free.remove(0);
        }
    }
    restaurant.check_staff();
    restaurant.staff_changed();
    return changed;
}

// Somebody has killed an employee.
void Rivals::replace_victim(Restaurant& r, Person& victim) {
    constexpr int32_t kAnger = 25;
    Game& g = game();
    if (r.company() == g.own_player_company()) tell_of_killing(r, victim);
    Company* const company = g.company_or_none(r.company());
    if (!company) return;
    const int32_t player = company->player();
    change_anger(player, kAnger);
    for (int32_t i = 0, count = r.staff().count; i < count; ++i) {
        Shift* const s = r.staff().at<Shift>(i);
        if (s->employee->person() != &victim) continue;
        // The record of the dismissed one is still readable.
        r.dismiss(s, false);
        ++g.played_city().employees_killed();
        if (!rival(player).is_computer()) return;
        const int32_t slot = s->slot;
        if (Shift* const other = hire_best(r, number(s->employee->profession()))) other->slot = slot;
        return;
    }
}

Outcome Rivals::instruct_manager(int32_t player, Restaurant& r) {
    constexpr int32_t kLevel = 3;
    struct Orders { int32_t freshness, condition, courtesy, haggling; };
    static constexpr Orders kOrders[] = {{30, 50, 0, -10}, {45, 65, 10, 0}, {55, 70, 10, 10}, {80, 75, 20, 20}, {30, 50, 0, -10}};   // by style
    if (rival(player).company()->level() < kLevel) return Outcome::Done;
    if (!r.manager()) {
        hire_best(r, number(Profession::Manager));
        if (!r.manager()) return Outcome::TryAgain;
    }
    // Any other style would leave the number of the player in all four.
    const Orders& o = kOrders[r.style()];
    r.least_freshness() = o.freshness;
    r.least_condition() = o.condition;
    r.courtesy() = o.courtesy;
    r.update_speeds();
    r.haggling() = o.haggling;
    r.staff_pressure() = 0;
    r.update_speeds();
    return Outcome::Done;
}

bool Rivals::hire_guard(Company& c) {
    if (!count_unemployed(game(), Role::Guard)) return false;
    Person* const p = find_unemployed(game(), Role::Guard);
    if (!p) return false;
    c.hire(p->id(), Role::Guard);
    return true;
}
Outcome Rivals::check_guards(int32_t player) {
    constexpr int32_t kMostTraining = 3, kMostRestaurants = 20, kQuarters = 4;
    constexpr int32_t kSalesPerGuard = 20'000;  // in a quarter, at the lowest difficulty
    Rival& rival = this->rival(player);
    Company& c = *rival.company();
    if (c.level() < 2) return Outcome::Done;
    if (c.guard_level() < kMostTraining && c.level() - c.guard_level() - 1 > 0) c.buy_guard_training();

    // Meant is the level of the strongest competitor, but the original asks for its own.
    Game& g = game();
    int32_t level = 0;
    for (int32_t i = 0, count = g.company_count(); i < count; ++i) if (g.company_or_none(i) != &c && level <= c.level()) level = c.level();
    if (level < 2) return Outcome::Done;
    int32_t most = rival.anger() / 40 + 1;
    if (level == 5) most = std::max(most, 2);

    int32_t wanted[kMostRestaurants], sum = 0;
    const int32_t restaurants = c.restaurants().count;
    for (int32_t i = 0; i < restaurants; ++i) {
        Restaurant& r = *c.restaurants().at<Restaurant>(i);
        float sales = 0;
        int32_t quarters = 0;
        for (int32_t q = g.quarter() - 1; q >= 0 && quarters < kQuarters; --q, ++quarters) sales = float(r.income(kAll, kAll, q) + sales);
        wanted[i] = quarters < 1 ? 1 : std::min(truncate(double(city_work_ports().settings().difficulty) * sales / (quarters * kSalesPerGuard)) + 1, most);
        sum += wanted[i];
    }
    sum += level == 5 ? 2 : level == 6 ? 4 : 0; // for the headquarters
    for (int32_t guards = c.available(int32_t(Role::Guard)); guards < sum && hire_guard(c); ++guards) {}
    for (int32_t i = 0, count = c.restaurants().count; i < count; ++i) {
        Restaurant& r = *c.restaurants().at<Restaurant>(i);
        int32_t guards = c.guards_of(&r, Role::Guard);
        while (guards > wanted[i] && withdraw_guard(c, r)) --guards;
        while (guards < wanted[i] && place_guard(c, r)) ++guards;
    }
    tell_window(game().page(), kGuardsHaveChanged);
    return Outcome::Done;
}
bool Rivals::place_guard(Company& c, Restaurant& r) {
    Building& home = *c.headquarters();
    for (int32_t i = 0, count = home.visitors().count; i < count; ++i) {
        Person& p = *home.visitor(i);
        if (p.role() != Role::Guard) continue;
        p.set_job(Job::Protect);
        p.go_to(*r.building(), Errand::Visit);
        p.partner() = r.number();
        return true;
    }
    return false;
}
bool Rivals::withdraw_guard(Company& c, Restaurant& r) {
    if (!c.guards_of(&r, Role::Guard)) return false;
    Henchman* guard = c.guard_of(&r, false);
    if (!guard) guard = c.guard_of(&r, true);
    if (!guard) return false;
    Person& p = *game().person(guard->person);
    if (p.inside()) p.sent_away() = 1;
    else if (c.headquarters()) p.settle_in(*c.headquarters());
    else c.dismiss(guard->person);
    p.set_job(Job::None);
    p.partner() = -1;
    return true;
}
} // namespace pc2::sim
