// The points of a company, by which the players are ranked.
#include <algorithm>
#include <cstring>
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/influence.h"
#include "sim/items.h"
#include "sim/player.h"
#include "sim/recipe.h"
#include "sim/restaurant.h"
#include "sim/rivals.h"
#include "sim/score.h"
#include "sim/warehouse.h"

// The points of a company at the end of a quarter. Some rules are odd, and they stay: comparisons with rivals mix sums with best values.
namespace pc2::sim {
namespace {
constexpr int32_t kGroups = kGuestGroups;
int32_t whole(double money) { return int32_t(int64_t(money)); }
int32_t share(int32_t part, int32_t all) { return part * 100 / all; }
void add(Score::Count& c, int32_t v) { c.total += v; c.best = std::max(c.best, v); }

template <class Visit> void each_company(Visit visit) {
    for (int32_t i = 0; i < kCompanies; ++i) if (Company* const c = game().company_or_none(i)) visit(*c);
}
template <class Visit> void each_rival_restaurant(Company& self, Visit visit) {
    each_company([&](Company& c) { if (&c != &self) for (Restaurant* r : items<Restaurant>(c.restaurants())) visit(r); });
}

void rate_buildings(Company& c, Score::Buildings& b, Score::Points& points) {
    constexpr int32_t kBuilt = 1500, kLeased = 600;
    City& city = game().played_city();
    b = {};
    points[0] = points[1] = 0;
    for (Restaurant* r : items<Restaurant>(c.restaurants())) {
        ++(r->bought() ? b.restaurants_built : b.restaurants_leased);
        points[0] += (r->size() + 1) * (r->bought() ? kBuilt : kLeased);
    }
    for (Warehouse* w : items<Warehouse>(c.warehouses())) {
        ++(w->is_built() ? b.warehouses_built : b.warehouses_leased);
        points[1] += (w->level() + 1) * (w->is_built() ? kBuilt : kLeased);
    }
    // The original never deletes this list.
    for (Building* p : items<Building>(*city.buildings_of(BuildingType::Police, nullptr, false))) b.police_stations += p->company() == c.number();

    int32_t rank = kCompanies, all_donations = 0;
    each_company([&](Company& other) {
        all_donations += city.police_donations()[other.number()];
        if (&other == &c) return;
        rank -= other.level() > c.level() || (other.level() == c.level() && other.headquarters_level_since() < c.headquarters_level_since());
    });
    b.police_donations = city.police_donations()[c.number()];
    points[2] = all_donations > 0 ? share(b.police_donations, all_donations) * 100 : 0;
    b.headquarters_level = c.level();
    b.headquarters_level_since = c.headquarters_level_since();
    points[3] = (rank + b.headquarters_level * 2) * 1000;
}

void rate_missions(Company& c, Score::Missions& m, Score::Points& points) {
    Player& player = *c.leader();
    City& city = game().played_city();
    m = {};
    for (int i = 0; i < 6; ++i) m.rating_improvements += player.learned_talents()[i];
    m.medals = player.medals().count;
    points[0] = (m.medals + m.rating_improvements * 10) * 100;
    m.is_mayor = city.best_sponsor() == c.number();
    points[1] = m.is_mayor ? 10'000 : 0;
    int32_t all_donations = 0;
    each_company([&](Company& other) { all_donations += city.mayor_donations()[other.number()]; });
    m.donations_to_mayor = city.mayor_donations()[c.number()];
    if (all_donations) points[1] += share(m.donations_to_mayor, all_donations) * 100;
    m.achieved = c.missions_achieved();
    m.failed = c.missions_failed();
    points[2] = std::max((m.achieved * 2 - m.failed) * 500, 0);
    points[3] = 0;
    if (Player::Tasks* const tasks = player.tasks().get()) {
        const auto goals = std::count_if(&tasks->achieved(0), &tasks->achieved(0) + Player::Tasks::kActive, [](uint8_t a) { return a != 0; });
        m.first_goal = goals > 0;
        m.second_goal = goals > 1;
        constexpr int32_t kPoints[] = {0, 5'000, 15'000, 30'000};
        points[3] = kPoints[goals];
    }
}

void rate_staff(Company& c, Score::Staff& s, Score::Points& points) {
    enum Profession : uint32_t { Cook, Manager, Service, ErrandBoy };   // values of the original
    const auto rate = [&](Score::Count& count, Profession p) {
        count = {};
        for (Restaurant* r : items<Restaurant>(c.restaurants())) add(count, r->count_staff(p));
        bool best = count.total != 0;
        each_company([&](Company& other) { if (&other != &c && other.workers(p) >= count.best) best = false; });
        return (count.total + best * 25) * 200;
    };
    points[0] = rate(s.cooks, Cook);
    points[1] = rate(s.service, Service);
    points[2] = rate(s.errand_boys, ErrandBoy);
    points[3] = rate(s.managers, Manager);
}

void rate_finances(Company& c, Score::Finances& f, Score::Points& points) {
    const int32_t quarter = game().quarter() - 1;
    struct Result { int32_t sales, profit, yield; };
    const auto result = [&](Restaurant* r) {
        const int32_t sales = whole(r->sales(kAll, quarter)), in = whole(r->income(kAll, kAll, quarter)), out = whole(r->expenses(kAll, kAll, quarter));
        return Result{sales, std::max(in - out, 0), out > 0 ? in / out : 0};
    };
    f = {};
    for (Restaurant* r : items<Restaurant>(c.restaurants())) {
        const Result v = result(r);
        add(f.sales, v.sales); add(f.profit, v.profit); add(f.yield, v.yield);
    }
    bool most_sales = f.sales.total != 0, most_profit = f.profit.total != 0, most_yield = f.yield.total != 0;
    each_rival_restaurant(c, [&](Restaurant* r) {
        const Result v = result(r);
        most_sales &= v.sales <= f.sales.best; most_profit &= v.profit <= f.profit.best; most_yield &= v.yield <= f.yield.best;
    });
    points[0] = f.sales.total / 100 + most_sales * 5000;
    points[1] = f.profit.total / 10 + most_profit * 5000;
    points[2] = (f.yield.total + most_yield * 10) * 500;
    f.cash = whole(c.money());
    points[3] = whole(c.money() * 0.0005);
}

void rate_advertising(Company& c, Score::Advertising& a, Score::Points& points) {
    const int32_t quarter = game().quarter() - 1;
    const auto spent = [&](Restaurant* r) { return whole(r->expenses(int32_t(Expense::RestaurantAdvertising), kAll, quarter)); };
    const auto influence = [](Restaurant* r) { Influence* const i = r->building()->influence().get(); return i ? i->radius() : -1; };
    a = {};
    for (Restaurant* r : items<Restaurant>(c.restaurants())) {
        a.expenses.best = std::max(a.expenses.best, spent(r));
        add(a.influence, influence(r));
        add(a.guests, r->guests_of_yesterday(kAll, kAll));
        add(a.lured_guests, r->lost_guests(kAll));
    }
    for (const Expense e : {Expense::CompanyAdvertising, Expense::RestaurantAdvertising, Expense::PosterAdvertising})
        a.expenses.total += whole(c.expenses(int32_t(e), kAll, quarter));
    bool most_expenses = a.expenses.total != 0, most_influence = a.influence.total != 0, most_guests = a.guests.total != 0,
        most_lured = a.lured_guests.total != 0;
    each_rival_restaurant(c, [&](Restaurant* r) {
        most_expenses &= spent(r) < a.expenses.best;
        most_influence &= influence(r) < a.influence.best;
        most_guests &= r->guests_of_today(kAll, kAll) < a.guests.best;
        most_lured &= r->lost_guests(kAll) < a.lured_guests.best;
    });
    points[0] = a.expenses.total * 2 / 5 + most_expenses * 5000;
    points[1] = (a.influence.total + most_influence * 500) * 10;
    points[2] = (a.guests.total + most_guests * 500) * 10;
    points[3] = (a.lured_guests.total + most_lured * 50) * 100;
}

void rate_recipes(Company& c, Score::Recipes& s, Score::Points& points) {
    s = {};
    s.total = c.recipes().count;
    s.on_menu = c.recipes_on_menu();
    bool longest_menu = true;
    each_company([&](Company& other) { longest_menu &= other.recipes_on_menu() <= s.on_menu; });
    points[0] = (s.total + longest_menu * 10) * 500;
    for (int32_t i = 0; i < c.recipes().count; ++i) {
        Recipe* const r = c.recipes().at<Recipe>(i);
        add(s.sold, r->sold(game().quarter() - 1, nullptr, kAll));
        for (int32_t group = 0; group < kGroups; ++group) s.best_rating = std::max(s.best_rating, r->rating_of(group));
        // The place in the list is taken for a group of guests; from the ninth recipe on this is not even a rating, and with more recipes than
        // the object has numbers behind its ratings the original reads other memory.
        if (reinterpret_cast<std::byte*>(&r->rating(i)) < reinterpret_cast<std::byte*>(r) + Recipe::kBytes) s.rating += r->rating_of(i);
    }
    if (s.total) s.rating /= s.total;
    points[1] = s.sold.total / 5 + s.sold.best;
    points[2] = s.rating * 400;
    s.contests_won = c.contests_won();
    s.contests_started = c.contests_started();
    points[3] = (s.contests_won + s.contests_started) * 1000;
}

void rate_crimes(Company& c, Score::Crimes& s, Score::Points& points) {
    s = {.annoyances = c.annoyances(), .most_annoyances = c.annoyances() != 0, .attacks = c.attacks(), .most_attacks = c.attacks() != 0,
         .shots = c.kills(), .fewest_shots = c.kills() != 0, .bombs_set = c.bombs_set(), .bombs_suffered = c.bombs_foiled()};
    each_company([&](Company& other) {
        s.most_annoyances &= other.annoyances() <= s.annoyances;
        s.most_attacks &= other.attacks() <= s.attacks;
        s.fewest_shots &= other.kills() >= s.shots;
    });
    points[0] = (s.annoyances + s.most_annoyances * 50) * 100;
    points[1] = (s.attacks + s.most_attacks * 50) * 100;
    points[2] = (s.shots + s.fewest_shots * 50) * 100;
    points[3] = s.bombs_set * 10'000;
}

void rate_ratings(Company& c, Score::Ratings& s, Score::Points& points) {
    s = {};
    for (Restaurant* r : items<Restaurant>(c.restaurants())) {
        for (int32_t group = 0; group < kGroups; ++group) {
            s.staff.best = std::max(s.staff.best, r->staff_rating(group));
            s.furniture.best = std::max(s.furniture.best, r->room_rating(group));
            s.menu.best = std::max(s.menu.best, r->menu_rating(group));
            s.overall.best = std::max(s.overall.best, r->rating(group, false));
        }
        s.staff.total += r->staff_rating(kAll);
        s.furniture.total += r->room_rating(kAll);
        s.menu.total += r->menu_rating(kAll);
        s.overall.total += r->rating(kAll, false);
    }
    int32_t* point = points;
    for (Score::Count* const count : {&s.staff, &s.furniture, &s.menu, &s.overall}) {
        if (c.restaurants().count) count->total /= c.restaurants().count;
        *point++ = count->total * 200;
    }
}
int32_t sum(const Score::Points& p) { return p[0] + p[1] + p[2] + p[3]; }
} // namespace

void Company::add_score() {
    auto* const s = static_cast<Score*>(host().allocate(sizeof(Score)));
    if (game().rivals()->rival(player()).state() == Plan::CloseDown) std::memset(s, 0, sizeof *s);
    else {
        rate_buildings(*this, s->buildings, s->building_points);
        rate_missions(*this, s->missions, s->mission_points);
        rate_staff(*this, s->staff, s->staff_points);
        rate_finances(*this, s->finances, s->finance_points);
        rate_advertising(*this, s->advertising, s->advertising_points);
        rate_recipes(*this, s->recipes, s->recipe_points);
        rate_crimes(*this, s->crimes, s->crime_points);
        rate_ratings(*this, s->ratings, s->rating_points);
        s->sums = {.buildings = sum(s->building_points), .staff = sum(s->staff_points), .recipes = sum(s->recipe_points), .finances = sum(s->finance_points),
                   .advertising = sum(s->advertising_points), .ratings = sum(s->rating_points), .missions = sum(s->mission_points),
                   .crimes = sum(s->crime_points), .total = 0};
        s->sums.total = s->sums.buildings + s->sums.staff + s->sums.recipes + s->sums.finances + s->sums.advertising + s->sums.ratings + s->sums.missions
            + s->sums.crimes;
    }
    scores().add(s);
}
} // namespace pc2::sim
