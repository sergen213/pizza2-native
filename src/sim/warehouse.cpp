// A warehouse: its stock, deliveries and customers.
#include "sim/warehouse.h"
#include <algorithm>
#include <span>
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/game_queries.h"
#include "sim/host.h"
#include "sim/restaurant.h"
#include "sim/window_events.h"

namespace pc2::sim {
void Warehouse::create() {
    stock().create(0);
    vtable() = host().vtable(Class::Warehouse);
    company() = city() = supplier() = kNone;
    level() = 1;
    unused_38() = rent() = 0;
    building() = nullptr;
    is_built() = 1;
    std::fill_n(customers(), kCustomers, Customer{});
}
void Warehouse::load(Reader& r) {
    r.read(name(), kNameBytes);
    for (int32_t* const v : {&company(), &city(), &level(), &unused_38()}) r.get(*v);
    r.get(is_built());
    r.get(rent());
    r.get(supplier());
    building() = game().city(city())->buildings().at<Building>(r.get<int32_t>());
    for (int32_t left = r.get<int32_t>(); left > 0; --left) {
        auto* const s = static_cast<Stock*>(host().allocate(sizeof(Stock)));
        r.get(*s);
        stock().add(s);
    }
    r.read(customers(), kCustomers * sizeof(Customer));
}
void Warehouse::save(Writer& w) {
    w.write(name(), kNameBytes);
    for (const int32_t v : {company(), city(), level(), unused_38()}) w.put(v);
    w.put(is_built());
    w.put(rent());
    w.put(supplier());
    w.put(game().city(city())->buildings().position_of(address_of(building().get())));
    w.put(stock().count);
    for (int32_t i = 0; i < stock().count; ++i) w.put(*stock().at<Stock>(i));
    w.write(customers(), kCustomers * sizeof(Customer));
}
void Warehouse::destroy() {
    vtable() = host().vtable(Class::Warehouse);
    stock().destroy();
}

// ---- stock ---------------------------------------------------------------------------------------------------------------
int32_t Warehouse::fill_percent() { return stock().count * 100 / capacity(); }
int32_t Warehouse::freshness() {
    int32_t sum = 0;
    for (int32_t i = 0; i < stock().count; ++i) sum += stock().at<Stock>(i)->freshness;
    return stock().count ? sum / 10 / stock().count : 0;
}
void Warehouse::age(int32_t hour) {
    constexpr int32_t kAgeing[] = {20, 15, 10};     // by level
    if (hour % 3) return;
    for (int32_t i = 0; i < stock().count; ++i) {
        Stock& s = *stock().at<Stock>(i);
        s.freshness = std::max(s.freshness + s.keeping / 10 - kAgeing[level()] - 10, 0);
    }
}
void Warehouse::restock() {
    City& c = *game().city(city());
    Supplier* const from = c.supplier(supplier());
    if (!from) return;
    Company& owner = *game().company_or_none(company());
    const int32_t load = capacity() / (level() + 1);    // one of the people who bring it
    const int32_t piles = std::min(capacity() - stock().count, load);
    from->delivered_today[company()] += piles;
    for (int32_t i = 0; i < piles; ++i) {
        auto* const s = static_cast<Stock*>(host().allocate(sizeof(Stock)));
        *s = {.grams = Stock::kFull, .freshness = from->freshness, .fresh_when_bought = 0, .keeping = from->quality,
            .price = float(owner.ingredient_price(c, from)), .column = 0, .row = 0, .delivered = 0};
        stock().add(s);
    }
    charge(c.price_level() * 100, Cost::Delivery);
    tell_window(game().page(), kCustomersHaveChanged);
}
void Warehouse::order_if_empty() {
    const auto is_on_its_way = [this] { return count_on_the_way(game(), Job::DeliverStock, Role::Supplier, building().get(), kAnyCompany) > 0; };
    constexpr int32_t kEnough = 33;
    if (fill_percent() > kEnough || is_on_its_way() || building()->hours_of_work() || supplier() == kNone) return;
    City& c = *game().city(city());
    c.send_suppliers(*this, *c.building_at(c.supplier(supplier())->place));
}
void Warehouse::choose_supplier(int32_t index) {
    supplier() = index;
    tell_window(game().page(), kCustomersHaveChanged);
    tell_window(game().page(), kPricesHaveChanged);
    if (index != kNone) order_if_empty();
}
Stock* Warehouse::take(int32_t restaurant) {
    Stock* const oldest = stock().at<Stock>(0);
    if (oldest) {
        stock().remove(0);
        if (const int32_t i = customer_index(restaurant); i != kNone) ++customers()[i].deliveries;
    }
    order_if_empty();
    return oldest;
}
void Warehouse::sell_stock() {
    Company& owner = *game().company_or_none(company());
    float value = 0;
    for (int32_t i = 0; i < stock().count; ++i) {
        Stock* const s = stock().at<Stock>(i);
        value = float(value + empty_stock(game(), *s, owner));
        host().release(s);
    }
    stock().clear();
    owner.pay(Expense::Ingredients, value, false, kAll);        // the original takes the money instead of giving it
}

// ---- customers -------------------------------------------------------------------------------------------------------------
int32_t Warehouse::customer_index(int32_t restaurant) {
    for (int32_t i = 0; i < kCustomers; ++i) if (customers()[i].used && customers()[i].restaurant == restaurant) return i;
    return kNone;
}
bool Warehouse::add_customer(int32_t restaurant) {
    if (supplies(restaurant)) return false;
    const auto all = std::span(customers(), kCustomers);
    const auto free = std::ranges::find(all, 0, &Customer::used);
    if (free == all.end()) return false;
    *free = {1, restaurant, 0};
    return true;
}
void Warehouse::remove_customer(Restaurant& r) {
    if (const int32_t i = customer_index(r.number()); i != kNone) customers()[i].used = customers()[i].restaurant = 0;
}
int32_t Warehouse::count_customers() { return int32_t(std::count_if(customers(), customers() + kCustomers, [](const Customer& c) { return c.used; })); }
int32_t Warehouse::share_of(int32_t restaurant) {
    const int32_t i = customer_index(restaurant);
    if (i == kNone) return 0;
    int32_t all = 0;
    for (const Customer& c : std::span(customers(), kCustomers)) if (c.used) all += c.deliveries;
    return all ? customers()[i].deliveries * 100 / all : 0;
}
void Warehouse::charge(float amount, Cost kind) {
    Company& owner = *game().company_or_none(company());
    const int32_t payers = count_customers();
    if (!payers) return void(owner.pay(Expense(kind), amount, false, kAll));
    const auto part = float(double(amount) / payers);
    for (const Customer& c : std::span(customers(), kCustomers)) if (c.used)
        owner.restaurants().at<Restaurant>(c.restaurant)->spend(int(kind), part, false, kAll);
}
} // namespace pc2::sim
