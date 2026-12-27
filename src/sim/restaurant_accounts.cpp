#include "sim/restaurant_internal.h"

namespace pc2::sim {
namespace {
// The money on the screen counts from this sum to the new one.
void show_money(int64_t before, int64_t change) { if (NumberDisplay* const d = game().money_display().get()) d->roll(before, change); }
} // namespace

// Without an account of that day this is the last one as well.
Account* Restaurant::account(int day) {
    const int count = accounts().count;
    if (day != kAll) for (int i = 0; i < count; ++i) if (Account* const a = accounts().at<Account>(i); a->day() == day) return a;
    return accounts().at<Account>(count - 1);
}

namespace {
// Sums are rounded to single precision after every account, except the result.
template <class Amount> double total(List& accounts, int year, int day, Amount add_amount) {
    float sum = 0;
    double exact = 0;
    for (int i = 0; i < accounts.count; ++i) {
        Account& a = *accounts.at<Account>(i);
        exact = sum;
        if (matches(year, a.year()) && matches(day, a.day())) add_amount(a, exact);
        sum = float(exact);
    }
    return exact;
}
void add(double& sum, const float* amounts, int from, int count) { for (int i = from; i < from + count; ++i) sum += amounts[i]; }
} // namespace

double Restaurant::sales(int year, int day) {
    return total(accounts(), year, day, [](Account& a, double& sum) { add(sum, a.income(), 0, kSales); });
}
double Restaurant::income(int kind, int year, int day) {
    return total(accounts(), year, day, [kind](Account& a, double& sum) { kind == kAll ? add(sum, a.income(), 0, kIncomes) : add(sum, a.income(), kind, 1); });
}
double Restaurant::expenses(int kind, int year, int day) {
    return total(accounts(), year, day, [kind](Account& a, double& sum) {
        kind == kAll ? add(sum, a.expenses(), 0, kExpenses) : add(sum, a.expenses(), kind, 1);
    });
}

// The groups of the expenses chart. Groups 4 and 5 are always empty.
double Restaurant::expense_group(int group, int day) {
    const auto of = [&](Expense kind) { return expenses(int(kind), kAll, day); };
    switch (group) {
    case 0: return of(Expense::Rent);
    case 1:
        return of(Expense::Helpers) + float(of(Expense::Guards) + float(of(Expense::Managers) + float(of(Expense::Waiters) + float(of(Expense::Cooks)))));
    case 2: return of(Expense::Ingredients);
    case 3: return of(Expense::PosterAdvertising) + float(of(Expense::RestaurantAdvertising));
    case 6: return of(Expense::Purchasing);
    }
    return 0;
}
double Restaurant::highest_expense_group() {
    float highest = 0;
    for (int day = 0; day < charted_days(); ++day)
        for (int group = 0; group < 7; ++group) if (const double sum = expense_group(group, day); sum > highest) highest = float(sum);
    return highest;
}

void Restaurant::earn(int kind, float amount, int day) {
    Account* const a = account(day);
    if (is_users(*this)) game().missions().count_income(truncate(amount));
    if (a) {
        a->income()[kind] = float(double(amount) + a->income()[kind]);
        Company& c = company_of(*this);
        change_shared(c.money(), [&](double m) { return std::min(m + amount, Company::kMostMoney); });
        if (c.money() >= 0) c.forget_overdraft();
    }
    if (kind < 9) {
        float& sales = sales_today()[kind][game().three_hours()];
        sales = float(double(amount) + sales);
    }
    if (game().loading()) return;
    if (is_users(*this)) show_money(int64_t(company_of(*this).money() - amount), int64_t(amount));
    tell_window(game().page(), kMoneyHasChanged);
}
bool Restaurant::spend(int kind, float amount, bool only_if_affordable, int day) {
    if (only_if_affordable && company_of(*this).money() - amount < 0) return false;
    if (Account* const a = account(day)) {
        a->expenses()[kind] = float(double(amount) + a->expenses()[kind]);
        change_shared(company_of(*this).money(), [&](double m) { return m - amount; });
    }
    if (game().loading()) return true;
    if (is_users(*this)) show_money(int64_t(company_of(*this).money() + amount), -int64_t(amount));
    tell_window(game().page(), kMoneyHasChanged);
    return true;
}

int Restaurant::guests(int type, int day) {
    int sum = 0;
    for (int d = 0; d < charted_days(); ++d) {
        if (!matches(day, d)) continue;
        for (int t = 0; t < kGuestGroups; ++t) if (matches(type, t)) sum += guests_by_day()[t][d];
    }
    return sum;
}
int Restaurant::most_guests_of_a_day() {
    int most = 0;
    for (int t = 0; t < kGuestGroups; ++t) for (int d = 0; d < charted_days(); ++d) most = std::max(most, guests_by_day()[t][d]);
    return most;
}

namespace {
template <class Sum, class Table> Sum sum_of(Table& table, int slots, int type, int slot) {
    Sum sum = 0;
    for (int s = 0; s < slots; ++s) {
        if (!matches(slot, s)) continue;
        for (int t = 0; t < kGuestGroups; ++t) if (matches(type, t)) sum += table[t][s];
    }
    return sum;
}
} // namespace
int Restaurant::guests_of_yesterday(int type, int slot) { return sum_of<int>(guests_yesterday(), kSlots + 1, type, slot); }
int Restaurant::guests_of_today(int type, int slot) { return sum_of<int>(guests_today(), kSlots, type, slot); }
double Restaurant::sales_of_yesterday(int type, int slot) { return sum_of<double>(sales_yesterday(), kSlots + 1, type, slot); }
int Restaurant::most_guests_of_yesterday(int slot) {
    int most = 0;
    for (int s = 0; s <= kSlots; ++s) if (matches(slot, s)) for (int t = 0; t < kGuestGroups; ++t) most = std::max(most, guests_yesterday()[t][s]);
    return most;
}
double Restaurant::best_sales_of_yesterday() {
    float best = 0;
    for (int t = 0; t < kGuestGroups; ++t) for (int s = 0; s <= kSlots; ++s) best = std::max(best, sales_yesterday()[t][s]);
    return best;
}
int Restaurant::lost_guests(int type) {
    int sum = 0;
    for (int t = 0; t < kGuestGroups; ++t) if (matches(type, t)) sum += guests_lost()[t];
    return sum;
}

int Restaurant::statistic(int which, int slot, int day) { return which >= 0 && which < kStatistics ? statistics()[which][day][slot] : day; }
int Restaurant::highest_statistic() {
    int highest = 0;
    for (auto& s : statistics()) for (const int value : s[1]) highest = std::max(highest, value);
    return highest;
}
} // namespace pc2::sim
