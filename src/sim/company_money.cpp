#include <algorithm>
#include <cstring>
#include "sim/advertising.h"
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/company_ports.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/influence.h"
#include "sim/items.h"
#include "sim/player.h"
#include "sim/recipe.h"
#include "sim/restaurant.h"
#include "sim/warehouse.h"

namespace pc2::sim {
namespace {
constexpr double kMostCash = 999'999'999.0;
constexpr float kPerHour = 1.0f / 24;                   // a played day has 24 hours; all running costs are per day
constexpr double kOverdraftInterest = 0.004f;           // per hour
constexpr int32_t kCompanyCampaignHours = 3;            // how often a campaign can change the taste of the guests

Statement* new_statement(int32_t quarter, int32_t year, Company& c) {
    auto* const s = static_cast<Statement*>(host().allocate(sizeof(Statement)));
    s->create(quarter, year, &c);
    return s;
}
// The original adds up in a float but returns the last sum before it is rounded.
class Sum {
public:
    void add(std::span<const float> categories, int32_t category) { exact_ = add_categories(rounded_, categories, category); rounded_ = float(exact_); }
    void skip() { exact_ = rounded_; }
    void add(double v) { rounded_ = float(v + rounded_); exact_ = rounded_; }
    double exact() const { return exact_; }
private:
    float rounded_ = 0;
    double exact_ = 0;
};
} // namespace

Statement* Company::statement(int32_t quarter) {
    for (Statement* s : items<Statement>(statements())) if (s->quarter == quarter) return s;
    return nullptr;
}
void Company::open_statement() {
    const Clock& now = game().clock();
    statements().add(new_statement(now.days, now.year, *this));
}

bool Company::pay(Expense what, float amount, bool only_with_cover, int32_t quarter) {
    if (quarter == kAny) quarter = game().quarter();
    if (only_with_cover && cash() - amount < 0) return false;
    if (Statement* const s = statement(quarter)) {
        cash() -= amount;
        s->expenses[size_t(what)] += amount;
    }
    if (!game().busy() && game().own_player_company() == number()) company_ports().show_payment(amount + cash(), amount);
    return true;
}
void Company::earn(Income what, float amount, int32_t quarter, bool silent) {
    CompanyPorts& ports = company_ports();
    if (quarter == kAny) {
        quarter = game().quarter();
        if (number() == game().own_player_company() && !silent) ports.count_income_for_missions(int32_t(int64_t(amount)));
    }
    if (Statement* const s = statement(quarter)) {
        cash() += amount;
        if (cash() > kMostCash) cash() = kMostCash;
        s->income[size_t(what)] += amount;
        if (cash() >= 0) forget_overdraft();
    }
    if (game().busy()) return;
    if (game().own_player_company() == number()) ports.show_income(cash() - amount, amount);
    ports.notify(Window::Info, Notice::MoneyChanged);
}
void Company::forget_overdraft() { if (cash() >= 0) overdrawn_hours() = 0; }

double Company::income(int32_t category, int32_t year, int32_t quarter) {
    Sum sum;
    for (Statement* s : items<Statement>(statements())) s->matches(year, quarter) ? sum.add(s->income, category) : sum.skip();
    return sum.exact();
}
double Company::expenses(int32_t category, int32_t year, int32_t quarter) {
    Sum sum;
    for (Statement* s : items<Statement>(statements())) s->matches(year, quarter) ? sum.add(s->expenses, category) : sum.skip();
    return sum.exact();
}
double Company::income_with_restaurants(int32_t category, int32_t quarter) {
    Sum sum;
    for (Statement* s : items<Statement>(statements())) s->quarter == quarter ? sum.add(s->income, category) : sum.skip();
    for (Restaurant* r : items<Restaurant>(restaurants())) sum.add(company_ports().income(r, category, kAny, quarter));
    return sum.exact();
}
double Company::profit(int32_t year, int32_t quarter) {
    float in = 0, out = 0;
    for (Statement* s : items<Statement>(statements())) {
        if (s->year != year || !s->matches(year, quarter)) continue;
        in = float(s->total_income() + in);
        out = float(s->total_expenses() + out);
    }
    return double(in) - out;
}
double Company::profit_of_last_year() {
    CompanyPorts& ports = company_ports();
    float sum = 0;
    const int32_t now = game().quarter();
    for (int32_t quarter = now - 1; quarter >= 0 && quarter >= now - 4; --quarter) {
        for (Restaurant* r : items<Restaurant>(restaurants())) {
            sum = float(ports.income(r, kAny, kAny, quarter) + sum);
            sum = float(sum - ports.expenses(r, kAny, kAny, quarter));
        }
    }
    return sum;
}
char* Company::statement_name(int32_t category, int32_t year, int32_t quarter) {
    if (quarter == kAny) {      // the last one of that year so far
        const Clock& now = game().clock();
        quarter = (year - int32_t(company_ports().start_year())) * 4 + (year == now.year ? now.shown_quarter : 3);
    }
    for (Statement* s : items<Statement>(statements())) if (s->year == year && s->quarter == quarter) return s->names[category];
    return nullptr;
}

// Runs in the first hour of the new quarter, whose statement is open already.
void Company::close_quarter(bool year_ends) {
    CompanyPorts& ports = company_ports();
    const int32_t year = game().clock().year - year_ends, quarter = game().quarter() - 1;
    Statement* const last = statement(quarter);
    if (number() == game().own_player_company()) ports.count_quarter_for_campaign();

    const int32_t stage = level();
    pay(Expense::Headquarters, float(double(stage * stage * 188) * game().city().price_level()), false, kAny);
    const float per_guard = float((100 - 30 * player()->talent(Talent::Guard)) * 500 / 100);
    for (Henchman* e : items<Henchman>(staff())) {
        if (e->role != Role::Guard) continue;
        const int32_t id = game().person(e->person)->partner();
        Restaurant* const r = id == -1 ? nullptr : restaurants().at<Restaurant>(id);
        r ? ports.pay(r, Expense::Guards, per_guard) : void(pay(Expense::Guards, per_guard, false, kAny));
    }
    for (Warehouse* w : items<Warehouse>(warehouses())) w->pay_rent();

    if (last) {
        size_t i = 0;
        for (Restaurant* r : items<Restaurant>(restaurants())) {
            std::strcpy(last->names[i], r->name());
            for (int32_t c = 0; c < kExpenseCategories; ++c) last->expenses[size_t(c)] = float(ports.expenses(r, c, year, quarter) + last->expenses[size_t(c)]);
            float sales = 0;
            for (int32_t c = 0; c < kSalesCategories; ++c) sales = float(ports.income(r, c, year, quarter) + sales);
            for (int32_t c = kSalesCategories; c < kIncomeCategories; ++c) last->income[size_t(c)] = float(ports.income(r, c, year, quarter) + last->income[size_t(c)]);
            last->income[i++] += sales;
        }
        for (; i < Statement::kNames; ++i) std::strcpy(last->names[i], ports.text(Text::Blank));
    }
    for (Restaurant* r : items<Restaurant>(restaurants())) ports.close_quarter(r, year_ends);
    if (year_ends) close_year(year);
}
void Company::close_year(int32_t year) {
    Statement* const total = new_statement(kWholeYear, year, *this);
    float of_restaurants = 0, all = 0;
    size_t i = 0;
    for (Restaurant* r : items<Restaurant>(restaurants())) {
        std::strcpy(total->names[i], r->name());
        const double earned = company_ports().income(r, kAny, year, kAny);
        of_restaurants = float(of_restaurants + earned);
        total->income[i] = float(earned + total->income[i]);
        ++i;
    }
    for (int32_t c = 0; c < kIncomeCategories; ++c) all = float(income(c, year, kAny) + all);
    // What the present restaurants did not earn came from those that are gone.
    float& former = total->income[size_t(Income::FormerRestaurants)];
    if (const double rest = double(all) - of_restaurants; rest > 0) former = float(rest + former);
    statements().add(total);
}

void Company::work_hour(int32_t hour, int32_t, int32_t) {
    CompanyPorts& ports = company_ports();
    ++player()->record()->hours;
    ports.move_reserve_to_cash(this);
    if (cash() < 0) {
        ++overdrawn_hours();
        pay(Expense::Interest, float(-(cash() * kOverdraftInterest)), false, kAny);
        const bool own = game().is_own(this);
        if (overdrawn_hours() > 48) own ? ports.end_own_game() : ports.give_up(this);
        else if (overdrawn_hours() == 36 && own) ports.message(Text::Overdrawn, Text::OverdrawnLastWarning);
        else if (overdrawn_hours() == 24 && own) ports.message(Text::Overdrawn, Text::OverdrawnWarning);
    }
    if (game().own_player_company() == number() && game().view() != Game::View::Results) {
        if (automatic() & kInventsRecipes) ports.invent_missing_recipe(player_number());
        if (automatic() & kChoosesMenu) ports.choose_menu(player_number());
    }
    for (int32_t payer = 0; payer < kCompanies; ++payer) {
        if (!protects()[payer]) continue;
        const float amount = float(protection_price()[payer] * double(kPerHour));
        game().company_or_none(payer)->pay(Expense::Crime, amount, false, kAny);
        earn(Income::ProtectionMoney, amount, kAny, false);
        ++protection_hours()[payer];
        const int32_t money = int32_t(int64_t(amount));
        protection_income()[payer] += money;
        if (number() == game().own_player_company()) ports.count_protection_for_campaign(money);
    }
    advertise(hour);
    for (Restaurant* r : items<Restaurant>(restaurants())) {
        ports.work_hour(r, hour);
        r->building()->influence()->fade();
    }
    for (Warehouse* w : items<Warehouse>(warehouses())) w->age(hour);
    for (Henchman* e : items<Henchman>(staff())) {
        if (e->role != Role::Guard) continue;
        int32_t& health = game().person(e->person)->health();
        health = std::min(health + 5, 100);
    }
}

// An hour of all advertising: its costs, its effect on the influence of the restaurants, and on what guests like to eat.
void Company::advertise(int32_t hour) {
    constexpr int32_t kEffectToCareAbout = 60;
    CompanyPorts& ports = company_ports();
    // Rewards and punishments from missions. They are counted anew every hour.
    int32_t free = game().missions().free_advertising(), dear = game().missions().dear_advertising();
    bool bad = false;
    const auto influence = [&](Restaurant* r, Advertising* a) {
        const double effect = a->effect();
        if (effect < -10) bad = true;
        r->building()->influence()->push(effect * (1.0 / 36), effect);
    };
    const auto per_hour = [](int32_t cost) { return float(cost * double(kPerHour)); };
    for (Advertising* a : items<Advertising>(advertising())) {
        if (!a->running()) continue;
        ports.set_running(a, true, number());
        switch (a->kind()) {
        case Advertising::Kind::Poster:
            ports.pay(restaurants().at<Restaurant>(a->restaurant()), Expense::PosterAdvertising, per_hour(a->daily_cost()));
            break;
        case Advertising::Kind::Restaurant: {
            int32_t cost = a->daily_cost();
            if (number() == game().own_player_company()) {
                if (free > 0) { --free; cost = 0; }
                else if (dear > 0) { --dear; cost = cost * 15 / 10; }
            }
            Restaurant* const r = restaurants().at<Restaurant>(a->restaurant());
            ports.pay(r, Expense::RestaurantAdvertising, per_hour(cost));
            influence(r, a);
            break;
        }
        case Advertising::Kind::Company: {
            pay(Expense::CompanyAdvertising, per_hour(a->daily_cost()), false, kAny);
            const int32_t tries = restaurants().count;
            for (Restaurant* r : items<Restaurant>(restaurants())) influence(r, a);
            if (hour % kCompanyCampaignHours != 0 || a->ingredient() <= 0) break;
            for (int32_t group = 0; group < kGuestGroups; ++group) {
                const int32_t effect = ports.effect_on_group(a, number(), group);
                if (effect <= kEffectToCareAbout) continue;
                const int32_t chance = (effect - kEffectToCareAbout) * 25 / 10;
                for (int32_t i = 0; i < tries; ++i)
                    if (int32_t(random().in_range(1, 100)) < chance) ports.make_favourite(game().city(), group, a->ingredient() - 1);
            }
            break;
        }
        }
    }
    if (bad && number() == game().own_player_company()) ports.warn_of_bad_advertising();
}
} // namespace pc2::sim
