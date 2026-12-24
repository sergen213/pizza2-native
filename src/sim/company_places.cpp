#include <algorithm>
#include <iterator>
#include "sim/advertising.h"
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/company_ports.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/influence.h"
#include "sim/items.h"
#include "sim/restaurant.h"
#include "sim/warehouse.h"

namespace pc2::sim {
// Every restaurant gets its own advertising, which does not run yet.
int32_t Company::add_restaurant(Restaurant* r) {
    const int32_t id = restaurants().add(r);
    auto* const a = static_cast<Advertising*>(host().allocate(Advertising::kBytes));
    company_ports().create_advertising(a, Advertising::Kind::Restaurant);
    a->restaurant() = id;
    advertising().add(a);
    return id;
}
void Company::remove_restaurant(Restaurant* r) {
    CompanyPorts& ports = company_ports();
    ports.send_everybody_out(r->building().get());
    for (int32_t i = advertising().count - 1; i >= 0; --i)
        if (Advertising* const a = advertising().at<Advertising>(i); a->restaurant() == r->id()) stop_advertising(a, true);
    restaurants().remove_item(address_of(r));
    for (Warehouse* w : items<Warehouse>(warehouses())) ports.stop_supply(w, r);
}
void Company::remove_warehouse(Warehouse* w) { warehouses().remove_item(address_of(w)); }

int32_t Company::restaurants_of_size(int32_t size_class) {
    int32_t n = 0;
    for (Restaurant* r : items<Restaurant>(restaurants())) n += r->size_class() == size_class;
    return n;
}
int32_t Company::built_restaurants() {
    int32_t n = 0;
    for (Restaurant* r : items<Restaurant>(restaurants())) n += r->is_built() != 0;
    return n;
}
Restaurant* Company::restaurant_nearest_to(Building* b) {
    CompanyPorts& ports = company_ports();
    Restaurant* nearest = nullptr;
    int32_t best = 999'999'999;
    const int32_t x = ports.x_of(b), y = ports.y_of(b);
    for (Restaurant* r : items<Restaurant>(restaurants())) {
        const int32_t dx = x - ports.x_of(r->building().get()), dy = y - ports.y_of(r->building().get());
        if (const int32_t square = dx * dx + dy * dy; square < best) { best = square; nearest = r; }
    }
    return nearest;
}
void Company::menu_changed() { for (Restaurant* r : items<Restaurant>(restaurants())) company_ports().menu_changed(r); }

Warehouse* Company::warehouse_in(Building* b) {
    for (Warehouse* w : items<Warehouse>(warehouses())) if (w->building().get() == b) return w;
    return nullptr;
}
int32_t Company::position_of_warehouse(Warehouse* w) { return warehouses().position_of(address_of(w)); }
Warehouse* Company::warehouse_for(Restaurant* r) {
    for (Warehouse* w : items<Warehouse>(warehouses())) if (company_ports().supplies(w, r->id())) return w;
    return nullptr;
}
void Company::supply_from(Restaurant* r, Warehouse* from) {
    CompanyPorts& ports = company_ports();
    for (Warehouse* w : items<Warehouse>(warehouses())) ports.stop_supply(w, r);
    ports.start_supply(from, r->id());
    ports.notify(Window::Info, Notice::SupplyChanged);
}
void Company::collect_warehouses(List& to, int32_t supplier) {
    for (Warehouse* w : items<Warehouse>(warehouses())) if (w->supplier() == supplier) to.add(w);
}
int32_t Company::usual_supplier() {
    if (!warehouses().count) return -1;
    // The original counts on top of whatever is in its memory at that moment, so it may choose any supplier. Here the count begins at 0.
    int32_t counts[City::kSuppliers] = {};
    for (Warehouse* w : items<Warehouse>(warehouses())) if (w->supplier() >= 0) ++counts[w->supplier()];
    return int32_t(std::max_element(std::begin(counts), std::end(counts)) - counts);
}
// Every warehouse of any company with the same supplier raises the price.
double Company::ingredient_price(City& city, Supplier* supplier) {
    List customers;
    customers.create(0);
    float price = 1.5f;                                                 // without a supplier
    if (supplier) {
        const int32_t index = city.index_of(*supplier);
        customers.clear();
        for (int32_t i = 0; i < Game::kCompanies; ++i) if (Company* const c = game().company(i)) c->collect_warehouses(customers, index);
        price = float((double(customers.count) * supplier->rise_per_warehouse + 1.0f) * supplier->price);
        if (number() == game().own_player_company()) {
            if (Missions::supplier_of(game().missions().cheap_supplier()) == index) price = float(price * 0.5);
            if (Missions::supplier_of(game().missions().dear_supplier()) == index) price = float(price * 1.5);
        }
    }
    const float result = float((1.0f - double(player()->talent(Talent::Purchaser)) * 0.03f) * (double(city.price_level()) * price));
    customers.destroy();
    return result;
}

Advertising* Company::advertising_of(int32_t restaurant) {
    for (Advertising* a : items<Advertising>(advertising())) if (a->kind() == Advertising::Kind::Restaurant && a->restaurant() == restaurant) return a;
    return nullptr;
}
Advertising* Company::company_advertising() {
    for (Advertising* a : items<Advertising>(advertising())) if (a->kind() == Advertising::Kind::Company) return a;
    return nullptr;
}
Advertising* Company::poster_on(Building* b) {
    for (Advertising* a : items<Advertising>(advertising())) if (a->kind() == Advertising::Kind::Poster && a->place() == b->place()) return a;
    return nullptr;
}
void Company::stop_advertising(Advertising* a, bool remove) {
    CompanyPorts& ports = company_ports();
    if (a->running()) {
        City& city = game().city();
        if (a->kind() == Advertising::Kind::Poster) {
            Building* const b = ports.building_at(city, a->place());
            Influence* const i = b->influence().get();
            i->advertising() = 0;
            i->medals() = 0;
            i->base() = 0;
            ports.redraw(city, b);
            ports.paint_poster(city, false, b, this);
        }
        if (a->kind() == Advertising::Kind::Restaurant) ports.send_advertiser_home(game().shown_restaurant().get());
        ports.set_running(a, false, number());
    }
    if (!remove && a->kind() != Advertising::Kind::Poster) return;
    advertising().remove_item(address_of(a));
    ports.destroy(a);
}
void Company::show_posters() {
    CompanyPorts& ports = company_ports();
    City& city = game().city();
    for (Advertising* a : items<Advertising>(advertising())) {
        if (!a->running() || a->kind() != Advertising::Kind::Poster) continue;
        if (Building* const b = ports.building_at(city, a->place())) ports.paint_poster(city, true, b, this);
    }
}
} // namespace pc2::sim
