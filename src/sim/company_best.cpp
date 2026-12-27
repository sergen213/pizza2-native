// The best of all quarters of every company, for the end of a game and the comparison of the companies.
#include <algorithm>
#include "sim/company.h"
#include "sim/game.h"
#include "sim/game_queries.h"
#include "sim/host.h"
#include "sim/score.h"

namespace pc2::sim {
namespace {
void raise(int32_t& best, int32_t value) { best = std::max(best, value); }
void raise(Score::Count& best, const Score::Count& c) {
    raise(best.total, c.total);
    raise(best.best, c.best);
}
// Two facts that belong together, from the quarter in which they earned most.
template <class... Facts> void take_better(int32_t& best_points, int32_t points, Facts... facts) {
    if (points <= best_points) return;
    best_points = points;
    ((*facts.first = *facts.second), ...);
}
template <class T> std::pair<T*, const T*> fact(T& best, const T& s) { return {&best, &s}; }

void add(Score& best, const Score& other) {
    const auto pairs = [](Score::Points& best_points, const Score::Points& points, auto& best_facts, const auto& facts) {
        auto* const to = reinterpret_cast<Score::Count*>(&best_facts);
        const auto* const from = reinterpret_cast<const Score::Count*>(&facts);
        for (int i = 0; i < 4; ++i) take_better(best_points[i], points[i], fact(to[i], from[i]));
    };
    pairs(best.building_points, other.building_points, best.buildings, other.buildings);
    pairs(best.mission_points, other.mission_points, best.missions, other.missions);
    pairs(best.rating_points, other.rating_points, best.ratings, other.ratings);
    take_better(best.finance_points[3], other.finance_points[3], fact(best.finances.cash, other.finances.cash));
    take_better(best.recipe_points[1], other.recipe_points[1], fact(best.recipes.sold, other.recipes.sold));
    take_better(best.recipe_points[2], other.recipe_points[2], fact(best.recipes.rating, other.recipes.rating),
        fact(best.recipes.best_rating, other.recipes.best_rating));
    take_better(best.recipe_points[3], other.recipe_points[3], fact(best.recipes.contests_won, other.recipes.contests_won),
        fact(best.recipes.contests_started, other.recipes.contests_started));

    raise(best.staff.cooks, other.staff.cooks);
    raise(best.staff.service, other.staff.service);
    raise(best.staff.errand_boys, other.staff.errand_boys);
    raise(best.staff.managers, other.staff.managers);
    raise(best.finances.sales, other.finances.sales);
    raise(best.finances.profit, other.finances.profit);
    raise(best.finances.yield, other.finances.yield);
    raise(best.advertising.expenses, other.advertising.expenses);
    raise(best.advertising.influence, other.advertising.influence);
    raise(best.advertising.guests, other.advertising.guests);
    raise(best.advertising.lured_guests, other.advertising.lured_guests);
    raise(best.recipes.total, other.recipes.total);
    raise(best.recipes.on_menu, other.recipes.on_menu);
    raise(best.crimes.annoyances, other.crimes.annoyances);
    raise(best.crimes.most_annoyances, other.crimes.most_annoyances);
    raise(best.crimes.attacks, other.crimes.attacks);
    raise(best.crimes.most_attacks, other.crimes.most_attacks);
    raise(best.crimes.shots, other.crimes.shots);
    raise(best.crimes.fewest_shots, other.crimes.fewest_shots);
    raise(best.crimes.bombs_set, other.crimes.bombs_set);
    raise(best.crimes.bombs_suffered, other.crimes.bombs_suffered);
}
int32_t sum(const Score::Points& p) { return p[0] + p[1] + p[2] + p[3]; }
} // namespace

void count_best_scores(Game& g, Ptr<Score> (&best)[kCompanies]) {
    for (int32_t c = 0; c < kCompanies; ++c) {
        Company* const company = g.company_or_none(c);
        if (!company) continue;
        auto* const b = static_cast<Score*>(host().allocate(sizeof(Score)));
        *b = {};
        best[c] = b;
        for (int32_t i = 0; i < company->scores().count; ++i) add(*b, *company->scores().at<Score>(i));
    }
    for (int32_t c = 0; c < kCompanies; ++c) {
        if (!g.company_or_none(c)) continue;
        Score& b = *best[c];
        // 5000 more for the company that no other one beats.
        const auto bonus = [&](auto fact) {
            const int32_t value = fact(b);
            for (int32_t i = 0; i < kCompanies && value; ++i)
                if (Company* const other = g.company_or_none(i); other && other->number() != c && value < fact(*best[i])) return 0;
            constexpr int32_t kBonusForTheBest = 5'000;
            return value ? kBonusForTheBest : 0;
        };
        b.staff_points[0] = b.staff.cooks.total + bonus([](const Score& s) { return s.staff.cooks.best; });
        b.staff_points[1] = b.staff.service.total + bonus([](const Score& s) { return s.staff.service.best; });
        b.staff_points[2] = b.staff.errand_boys.total + bonus([](const Score& s) { return s.staff.errand_boys.best; });
        b.staff_points[3] = b.staff.managers.total + bonus([](const Score& s) { return s.staff.managers.best; });
        b.finance_points[0] = b.finances.sales.total / 100 + bonus([](const Score& s) { return s.finances.sales.best; });
        b.finance_points[1] = b.finances.profit.total / 10 + bonus([](const Score& s) { return s.finances.profit.best; });
        b.finance_points[2] = b.finances.yield.total * 500 + bonus([](const Score& s) { return s.finances.yield.best; });
        b.advertising_points[0] = b.advertising.expenses.total * 2 / 5 + bonus([](const Score& s) { return s.advertising.expenses.best; });
        b.advertising_points[1] = b.advertising.influence.total * 10 + bonus([](const Score& s) { return s.advertising.influence.best; });
        b.advertising_points[2] = b.advertising.guests.total * 10 + bonus([](const Score& s) { return s.advertising.guests.best; });
        b.advertising_points[3] = b.advertising.lured_guests.total * 100 + bonus([](const Score& s) { return s.advertising.lured_guests.best; });
        b.crime_points[0] = b.crimes.annoyances * 100 + bonus([](const Score& s) { return s.crimes.most_annoyances; });
        b.crime_points[1] = b.crimes.attacks * 100 + bonus([](const Score& s) { return s.crimes.most_attacks; });
        b.crime_points[2] = b.crimes.shots * 100 + bonus([](const Score& s) { return s.crimes.fewest_shots; });
        b.crime_points[3] = b.crimes.bombs_set * 10'000;
        b.recipe_points[0] = bonus([](const Score& s) { return s.recipes.on_menu; }) ? b.recipes.total * 500 : 0;

        b.sums = {.buildings = sum(b.building_points), .staff = sum(b.staff_points), .recipes = sum(b.recipe_points), .finances = sum(b.finance_points),
                  .advertising = sum(b.advertising_points), .ratings = sum(b.rating_points), .missions = sum(b.mission_points), .crimes = sum(b.crime_points),
                  .total = 0};
        const Score::Sums& s = b.sums;
        b.sums.total = s.buildings + s.staff + s.recipes + s.finances + s.advertising + s.ratings + s.missions + s.crimes;
    }
}
} // namespace pc2::sim
