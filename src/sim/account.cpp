// What a company or restaurant earned and spent in a year, by day and kind.
#include "sim/account.h"
#include <algorithm>
#include <cstring>
#include "sim/company.h"
#include "sim/host.h"
#include "sim/items.h"
#include "sim/recipe.h"
#include "sim/restaurant.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"

namespace pc2::sim {
namespace {
double sum(std::span<const float> values, double start = 0) {
    for (const float v : values) start += v;
    return start;
}
} // namespace

Account* Account::create_for(int32_t on_day, int32_t in_year, Company* company) {
    create(on_day, in_year);
    restaurants() = 0;
    for (Restaurant* r : items<Restaurant>(company->restaurants())) std::strcpy(name(restaurants()++), r->name());
    return this;
}
Account* Account::create(int32_t on_day, int32_t in_year) {
    vtable() = host().vtable(Class::Account);
    std::fill_n(expenses(), kExpenses, 0.0f);
    std::fill_n(income(), kIncomes, 0.0f);
    for (int i = 0; i < kNames; ++i) std::strcpy(name(i), texts()[text_id::kSpace]);
    restaurants() = -1;
    day() = on_day;
    year() = in_year;
    return this;
}
Account* new_account(int32_t day, int32_t year) { return static_cast<Account*>(host().allocate(Account::kBytes))->create(day, year); }
Account* Account::load(Reader& in) {
    vtable() = host().vtable(Class::Account);
    read(in);
    return this;
}
double Account::total_income() { return sum({income(), size_t(kIncomes)}); }
double Account::total_expenses() { return sum({expenses(), size_t(kExpenses)}); }
bool Account::matches(int32_t in_year, int32_t on_day) {
    if (day() == kWholeYear && on_day != kWholeYear) return false;
    return (in_year == kAll || year() == in_year) && (on_day == kAll || day() == on_day);
}
double add_kinds(float start, std::span<const float> kinds, int32_t kind) { return kind == kAll ? sum(kinds, start) : double(kinds[size_t(kind)]) + start; }

void Account::read(Reader& in) {
    in.read(income(), kIncomes * sizeof(float));
    in.read(expenses(), kExpenses * sizeof(float));
    in.read(name(0), kNames * kNameBytes);
    in.read(&day(), 4);
    in.read(&restaurants(), 4);
    in.read(&year(), 4);
}
void Account::save(Writer& out) {
    out.write(income(), kIncomes * sizeof(float));
    out.write(expenses(), kExpenses * sizeof(float));
    out.write(name(0), kNames * kNameBytes);
    out.write(&day(), 4);
    out.write(&restaurants(), 4);
    out.write(&year(), 4);
}
} // namespace pc2::sim
