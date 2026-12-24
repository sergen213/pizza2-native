#include <algorithm>
#include "sim/company.h"
#include "sim/company_ports.h"
#include "sim/game.h"
#include "sim/items.h"
#include "sim/recipe.h"
#include "sim/restaurant.h"

// What the pages with diagrams show: for one restaurant, or the sum of all when none is given. The highest values scale the diagrams.
namespace pc2::sim {
namespace {
constexpr int32_t kGroups = kGuestGroups;
constexpr int32_t kTimes = 9;                           // of the day
constexpr int32_t kDishes = 9;                          // shown; a restaurant has up to 20
constexpr int32_t kCostKinds = 7, kCapacityKinds = 4;
int32_t quarters_to_show() { return std::min(game().quarter(), 100); }

template <class Value> int32_t total(Company& c, Value value) {
    int32_t sum = 0;
    for (Restaurant* r : items<Restaurant>(c.restaurants())) sum += value(r);
    return sum;
}
template <class Value> double total_money(Company& c, Value value) {
    float sum = 0;
    for (Restaurant* r : items<Restaurant>(c.restaurants())) sum = float(value(r) + sum);
    return sum;
}
} // namespace

int32_t Company::guests(int32_t group, int32_t time, Restaurant* one) {
    const auto value = [&](Restaurant* r) { return company_ports().guests(r, group, time); };
    return one ? value(one) : total(*this, value);
}
int32_t Company::most_guests(Restaurant* one) {
    if (one) return company_ports().most_guests(one, kAny);
    int32_t most = 0;
    for (int32_t group = 0; group < kGroups; ++group)
        for (int32_t time = 0; time < kTimes; ++time) most = std::max(most, guests(group, time, nullptr));
    return most;
}
int32_t Company::guests_in_quarter(int32_t group, int32_t quarter, Restaurant* one) {
    const auto value = [&](Restaurant* r) { return company_ports().guests_in_quarter(r, group, quarter); };
    return one ? value(one) : total(*this, value);
}
int32_t Company::most_guests_in_a_quarter(Restaurant* one) {
    if (one) return company_ports().most_guests_in_a_quarter(one);
    int32_t most = 0;
    for (int32_t quarter = 0; quarter < quarters_to_show(); ++quarter)
        for (int32_t group = 0; group < kGroups; ++group) most = std::max(most, guests_in_quarter(group, quarter, nullptr));
    return most;
}
double Company::sales(int32_t group, int32_t time, Restaurant* one) {
    const auto value = [&](Restaurant* r) { return company_ports().sales_to(r, group, time); };
    return one ? value(one) : total_money(*this, value);
}
double Company::most_sales(Restaurant* one) {
    if (one) return company_ports().most_sales(one);
    double most = 0;
    for (int32_t group = 0; group < kGroups; ++group)
        for (int32_t time = 0; time < kTimes; ++time) most = std::max(most, sales(group, time, nullptr));
    return most;
}
double Company::dish_sales(int32_t dish, int32_t quarter, Restaurant* one) {
    const auto value = [&](Restaurant* r) { return company_ports().income(r, dish, kAny, quarter); };
    return one ? value(one) : total_money(*this, value);
}
double Company::most_dish_sales(Restaurant* one) {
    float most = 0;
    for (int32_t quarter = 0; quarter < quarters_to_show(); ++quarter)
        for (int32_t dish = 0; dish < kDishes; ++dish) most = std::max(most, float(dish_sales(dish, quarter, one)));
    return most;
}
double Company::fixed_costs(int32_t kind, int32_t quarter, Restaurant* one) {
    const auto value = [&](Restaurant* r) { return company_ports().fixed_costs(r, kind, quarter); };
    return one ? value(one) : total_money(*this, value);
}
double Company::most_fixed_costs(Restaurant* one) {
    if (one) return company_ports().most_fixed_costs(one);
    double most = 0;
    for (int32_t quarter = 0; quarter < quarters_to_show(); ++quarter)
        for (int32_t kind = 0; kind < kCostKinds; ++kind) most = std::max(most, fixed_costs(kind, quarter, nullptr));
    return most;
}
int32_t Company::use_of_capacity(int32_t kind, int32_t time, Restaurant* one) {
    const auto value = [&](Restaurant* r) { return company_ports().use_of_capacity(r, kind, time); };
    return one ? value(one) : total(*this, value);
}
int32_t Company::most_use_of_capacity(Restaurant* one) {
    if (one) return company_ports().most_use_of_capacity(one);
    int32_t most = 0;
    for (int32_t kind = 0; kind < kCapacityKinds; ++kind)
        for (int32_t time = 0; time < kTimes; ++time) most = std::max(most, use_of_capacity(kind, time, nullptr));
    return most;
}
} // namespace pc2::sim
