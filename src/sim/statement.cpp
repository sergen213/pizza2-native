#include "sim/statement.h"
#include <cstring>
#include "sim/company.h"
#include "sim/company_ports.h"
#include "sim/host.h"
#include "sim/items.h"
#include "sim/restaurant.h"

namespace pc2::sim {
namespace {
double sum(std::span<const float> values, double start = 0) {
    for (const float v : values) start += v;
    return start;
}
} // namespace

Statement* Statement::create(int32_t in_quarter, int32_t in_year, Company* company) {
    create_for_restaurant(in_quarter, in_year);
    restaurants = 0;
    for (Restaurant* r : items<Restaurant>(company->restaurants())) std::strcpy(names[restaurants++], r->name());
    return this;
}
Statement* Statement::create_for_restaurant(int32_t in_quarter, int32_t in_year) {
    vtable = host().vtable(Class::Statement);
    expenses.fill(0);
    income.fill(0);
    for (auto& name : names) std::strcpy(name, company_ports().text(Text::Blank));
    restaurants = -1;
    quarter = in_quarter;
    year = in_year;
    return this;
}
Statement* Statement::load(Reader& in) {
    vtable = host().vtable(Class::Statement);
    read(in);
    return this;
}
double Statement::total_income() { return sum(income); }
double Statement::total_expenses() { return sum(expenses); }
bool Statement::matches(int32_t in_year, int32_t in_quarter) const {
    if (quarter == kWholeYear && in_quarter != kWholeYear) return false;
    return (in_year == kAny || year == in_year) && (in_quarter == kAny || quarter == in_quarter);
}
double add_categories(float start, std::span<const float> categories, int32_t category) {
    return category == kAny ? sum(categories, start) : double(categories[size_t(category)]) + start;
}

void Statement::read(Reader& in) {
    in.read(&income, sizeof income);
    in.read(&expenses, sizeof expenses);
    in.read(names, sizeof names);
    in.read(&quarter, sizeof quarter);
    in.read(&restaurants, sizeof restaurants);
    in.read(&year, sizeof year);
}
void Statement::write(Writer& out) const {
    out.put(income);
    out.put(expenses);
    out.write(names, sizeof names);
    out.put(quarter);
    out.put(restaurants);
    out.put(year);
}
} // namespace pc2::sim
