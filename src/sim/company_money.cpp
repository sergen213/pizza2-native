// Income, expenses, debts and advertising of a company.
#include <algorithm>
#include <cstring>
#include "sim/ad_campaign.h"
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/game.h"
#include "sim/game_ports.h"
#include "sim/game_start.h"
#include "sim/gui_menu.h"
#include "sim/host.h"
#include "sim/influence.h"
#include "sim/items.h"
#include "sim/messages.h"
#include "sim/number_display.h"
#include "sim/player.h"
#include "sim/recipe.h"
#include "sim/restaurant.h"
#include "sim/rivals.h"
#include "sim/rounding.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"
#include "sim/warehouse.h"
#include "sim/window_events.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
constexpr float kPerHour = 1.0f / 24;                   // a played day has 24 hours; all running costs are per day
constexpr double kOverdraftInterest = 0.004f;           // per hour
constexpr int32_t kHoursToWarning = 24, kHoursToLastWarning = 36, kHoursToBankruptcy = 48;     // with less than nothing
constexpr int32_t kBlank = 16, kDebtWarning = 144, kDebtLastWarning = 145;   // phrases
constexpr int32_t kCompanyCampaignHours = 3;            // how often a campaign can change the taste of the guests

Account* new_company_account(int32_t quarter, int32_t year, Company& c) {
    auto* const s = static_cast<Account*>(host().allocate(Account::kBytes));
    s->create_for(quarter, year, &c);
    return s;
}
// The original adds up in a float but returns the last sum before it is rounded.
class Sum {
public:
    void add(std::span<const float> kinds, int32_t kind) { exact_ = add_kinds(rounded_, kinds, kind); rounded_ = float(exact_); }
    void skip() { exact_ = rounded_; }
    void add(double v) { rounded_ = float(v + rounded_); exact_ = rounded_; }
    double exact() const { return exact_; }
private:
    float rounded_ = 0;
    double exact_ = 0;
};

// The money on the screen counts from this sum to the new one.
void show_money(double before, int64_t change) { if (NumberDisplay* const d = game().money_display().get()) d->roll(int64_t(before), change); }
int32_t warn(int32_t title, int32_t text) {
    return game().messages().tell(statement::kNone, MessageKind::Warning, -1, -1, nullptr, false, texts()[title], texts()[text]);
}
void warn_of_debt(int32_t text) { warn(text_id::kAccountOverdrawn, text); }
void warn_of_bad_advertising() {                        // unless the user still has that letter
    constexpr int32_t kThisWarning = 2;
    Messages& all = game().messages();
    if (!all.with_tag(kThisWarning)) all.set_tag(warn(text_id::kBadAdvertising, text_id::kAdvertisingDoesHarm), kThisWarning);
}
} // namespace

Account* Company::account(int32_t quarter) {
    for (Account* s : items<Account>(accounts())) if (s->day() == quarter) return s;
    return nullptr;
}
void Company::open_account() {
    const Clock& now = game().clock();
    accounts().add(new_company_account(now.days, now.year, *this));
}

bool Company::pay(Expense what, float amount, bool only_with_cover, int32_t quarter) {
    if (quarter == kAll) quarter = game().quarter();
    if (only_with_cover && money() - amount < 0) return false;
    if (Account* const s = account(quarter)) {
        change_shared(money(), [&](double m) { return m - amount; });
        s->expenses()[size_t(what)] += amount;
    }
    if (!game().loading() && game().own_player_company() == number()) show_money(amount + money(), -int64_t(amount));
    return true;
}
void Company::earn(Income what, float amount, int32_t quarter, bool silent) {
    if (quarter == kAll) {
        quarter = game().quarter();
        if (number() == game().own_player_company() && !silent) game().missions().count_income(int32_t(int64_t(amount)));
    }
    if (Account* const s = account(quarter)) {
        change_shared(money(), [&](double m) { return std::min(m + amount, double(kMostMoney)); });
        s->income()[size_t(what)] += amount;
        if (money() >= 0) forget_overdraft();
    }
    if (game().loading()) return;
    if (game().own_player_company() == number()) show_money(money() - amount, int64_t(amount));
    tell_window(game().page(), kMoneyHasChanged);
}
void Company::forget_overdraft() { if (money() >= 0) hours_in_debt() = 0; }

double Company::income(int32_t category, int32_t year, int32_t quarter) {
    Sum sum;
    for (Account* s : items<Account>(accounts())) s->matches(year, quarter) ? sum.add({s->income(), kIncomes}, category) : sum.skip();
    return sum.exact();
}
double Company::expenses(int32_t category, int32_t year, int32_t quarter) {
    Sum sum;
    for (Account* s : items<Account>(accounts())) s->matches(year, quarter) ? sum.add({s->expenses(), kExpenses}, category) : sum.skip();
    return sum.exact();
}
double Company::income_with_restaurants(int32_t category, int32_t quarter) {
    Sum sum;
    for (Account* s : items<Account>(accounts())) s->day() == quarter ? sum.add({s->income(), kIncomes}, category) : sum.skip();
    for (Restaurant* r : items<Restaurant>(restaurants())) sum.add(r->income(category, kAll, quarter));
    return sum.exact();
}
double Company::profit(int32_t year, int32_t quarter) {
    float in = 0, out = 0;
    for (Account* s : items<Account>(accounts())) {
        if (s->year() != year || !s->matches(year, quarter)) continue;
        in = float(s->total_income() + in);
        out = float(s->total_expenses() + out);
    }
    return double(in) - out;
}
double Company::profit_of_last_year() {
    float sum = 0;
    const int32_t now = game().quarter();
    for (int32_t quarter = now - 1; quarter >= 0 && quarter >= now - 4; --quarter) {
        for (Restaurant* r : items<Restaurant>(restaurants())) {
            sum = float(r->income(kAll, kAll, quarter) + sum);
            sum = float(sum - r->expenses(kAll, kAll, quarter));
        }
    }
    return sum;
}
char* Company::account_name(int32_t category, int32_t year, int32_t quarter) {
    if (quarter == kAll) {      // the last one of that year so far
        const Clock& now = game().clock();
        quarter = (year - int32_t(game_ports().start_year())) * 4 + (year == now.year ? now.shown_quarter : 3);
    }
    for (Account* s : items<Account>(accounts())) if (s->year() == year && s->day() == quarter) return s->name(category);
    return nullptr;
}

// Runs in the first hour of the new quarter, whose account is open already.
void Company::close_quarter(bool year_ends) {
    const int32_t year = game().clock().year - year_ends, quarter = game().quarter() - 1;
    Account* const last = account(quarter);
    if (number() == game().own_player_company()) game().player(0)->tasks()->break_series();

    const int32_t stage = level();
    constexpr int32_t kUpkeep = 188;
    pay(Expense::Headquarters, float(double(stage * stage * kUpkeep) * game().played_city().price_level()), false, kAll);
    const float per_guard = float(guard_wage(leader()->talent(Talent::Guard)));
    for (Henchman* e : items<Henchman>(staff())) {
        if (e->role != Role::Guard) continue;
        const int32_t id = game().person(e->person)->partner();
        Restaurant* const r = id == -1 ? nullptr : restaurants().at<Restaurant>(id);
        r ? r->spend(int(Expense::Guards), per_guard, false, kAll) : pay(Expense::Guards, per_guard, false, kAll);
    }
    for (Warehouse* w : items<Warehouse>(warehouses())) w->pay_rent();

    if (last) {
        size_t i = 0;
        for (Restaurant* r : items<Restaurant>(restaurants())) {
            std::strcpy(last->name(int(i)), r->name());
            for (int32_t c = 0; c < kExpenses; ++c) last->expenses()[size_t(c)] = float(r->expenses(c, year, quarter) + last->expenses()[size_t(c)]);
            float sales = 0;
            for (int32_t c = 0; c < kSales; ++c) sales = float(r->income(c, year, quarter) + sales);
            for (int32_t c = kSales; c < kIncomes; ++c) last->income()[size_t(c)] = float(r->income(c, year, quarter) + last->income()[size_t(c)]);
            last->income()[i++] += sales;
        }
        for (; i < size_t(Account::kNames); ++i) std::strcpy(last->name(int(i)), texts()[kBlank]);
    }
    for (Restaurant* r : items<Restaurant>(restaurants())) r->pass_day(year_ends);
    if (year_ends) close_year(year);
}
void Company::close_year(int32_t year) {
    Account* const total = new_company_account(Account::kWholeYear, year, *this);
    float of_restaurants = 0, all = 0;
    size_t i = 0;
    for (Restaurant* r : items<Restaurant>(restaurants())) {
        std::strcpy(total->name(int(i)), r->name());
        const double earned = r->income(kAll, year, kAll);
        of_restaurants = float(of_restaurants + earned);
        total->income()[i] = float(earned + total->income()[i]);
        ++i;
    }
    for (int32_t c = 0; c < kIncomes; ++c) all = float(income(c, year, kAll) + all);
    // What the present restaurants did not earn came from those that are gone.
    float& former = total->income()[size_t(Income::FormerRestaurants)];
    if (const double rest = double(all) - of_restaurants; rest > 0) former = float(rest + former);
    accounts().add(total);
}

void Company::work_hour(int32_t hour, int32_t, int32_t) {
    Rivals& rivals = *game().rivals();
    ++leader()->record()->hours();
    rivals.give_from_reserve(*this);
    if (money() < 0) {
        ++hours_in_debt();
        pay(Expense::Interest, float(-(money() * kOverdraftInterest)), false, kAll);
        const bool own = game().is_own(this);
        if (hours_in_debt() > kHoursToBankruptcy) {
            if (own) window_ports().menu().tell_game(gui::Note(GameNote::Bankrupt), 0);
            else rivals.close_down(*this);
        }
        else if (hours_in_debt() == kHoursToLastWarning && own) warn_of_debt(kDebtLastWarning);
        else if (hours_in_debt() == kHoursToWarning && own) warn_of_debt(kDebtWarning);
    }
    if (game().own_player_company() == number() && game().view() != Game::PizzaView) {
        if (automatic() & kInventsRecipes) rivals.invent_missing_recipe(player());
        if (automatic() & kChoosesMenu) rivals.choose_menu(player());
    }
    for (int32_t payer = 0; payer < kCompanies; ++payer) {
        if (!protects()[payer]) continue;
        const float amount = float(protection_price()[payer] * double(kPerHour));
        game().company_or_none(payer)->pay(Expense::Crime, amount, false, kAll);
        earn(Income::ProtectionMoney, amount, kAll, false);
        ++protection_hours()[payer];
        const int32_t money = int32_t(int64_t(amount));
        protection_income()[payer] += money;
        if (Goals& goals = *game().player(0)->tasks(); number() == game().own_player_company())
            goals.set_progress(Goals::kProtectionMoney, goals.progress(Goals::kProtectionMoney) + money);
    }
    advertise(hour);
    for (Restaurant* r : items<Restaurant>(restaurants())) {
        r->pass_hour(hour);
        r->building()->influence()->fade();
    }
    for (Warehouse* w : items<Warehouse>(warehouses())) w->age(hour);
    for (Henchman* e : items<Henchman>(staff())) {
        if (e->role != Role::Guard) continue;
        int32_t& health = game().person(e->person)->health();
        constexpr int32_t kRecovery = 5;
        health = std::min(health + kRecovery, 100);
    }
}

// An hour of all advertising: its costs, its effect on the influence of the restaurants, and on what guests like to eat.
void Company::advertise(int32_t hour) {
    constexpr int32_t kEffectToCareAbout = 60, kBadEffect = -10;
    // Rewards and punishments from missions. They are counted anew every hour.
    int32_t free = game().missions().free_advertising(), dear = game().missions().dear_advertising();
    bool bad = false;
    const auto influence = [&](Restaurant* r, AdCampaign* a) {
        const double effect = a->effect();
        if (effect < kBadEffect) bad = true;
        r->building()->influence()->push(effect * (1.0 / 36), effect);
    };
    const auto per_hour = [](int32_t cost) { return float(cost * double(kPerHour)); };
    // Saved games can have campaigns for a restaurant that was given up while the page about them was open. The original crashes here.
    for (int32_t i = campaigns().count - 1; i >= 0; --i)
        if (AdCampaign* const a = campaigns().at<AdCampaign>(i); a->running() && a->kind() != AdCampaign::Kind::Company
            && !restaurants().at<Restaurant>(a->restaurant())) stop_advertising(a, true);
    for (AdCampaign* a : items<AdCampaign>(campaigns())) {
        if (!a->running()) continue;
        a->start(true, number());
        switch (a->kind()) {
        case AdCampaign::Kind::Poster:
            restaurants().at<Restaurant>(a->restaurant())->spend(int(Expense::PosterAdvertising), per_hour(a->daily_cost()), false, kAll);
            break;
        case AdCampaign::Kind::Restaurant: {
            int32_t cost = a->daily_cost();
            if (number() == game().own_player_company()) {
                if (free > 0) { --free; cost = 0; }
                else if (dear > 0) { --dear; cost = half_as_much_again(cost); }
            }
            Restaurant* const r = restaurants().at<Restaurant>(a->restaurant());
            r->spend(int(Expense::RestaurantAdvertising), per_hour(cost), false, kAll);
            influence(r, a);
            break;
        }
        case AdCampaign::Kind::Company: {
            pay(Expense::CompanyAdvertising, per_hour(a->daily_cost()), false, kAll);
            const int32_t tries = restaurants().count;
            for (Restaurant* r : items<Restaurant>(restaurants())) influence(r, a);
            if (hour % kCompanyCampaignHours != 0 || a->ingredient() <= 0) break;
            for (int32_t group = 0; group < kGuestGroups; ++group) {
                const int32_t effect = a->rating_for(number(), group);
                if (effect <= kEffectToCareAbout) continue;
                const int32_t chance = (effect - kEffectToCareAbout) * 25 / 10;
                for (int32_t i = 0; i < tries; ++i)
                    if (int32_t(random().in_range(1, 100)) < chance) game().played_city().raise_favourite(group, a->ingredient() - 1);
            }
            break;
        }
        }
    }
    if (bad && number() == game().own_player_company()) warn_of_bad_advertising();
}
} // namespace pc2::sim
