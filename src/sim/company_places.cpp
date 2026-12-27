// The restaurants and warehouses of a company.
#include <algorithm>
#include <iterator>
#include "sim/ad_campaign.h"
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/game_people.h"
#include "sim/host.h"
#include "sim/influence.h"
#include "sim/items.h"
#include "sim/player.h"
#include "sim/restaurant.h"
#include "sim/warehouse.h"
#include "sim/window_events.h"

namespace pc2::sim {
// Every restaurant gets its own advertising, which does not run yet.
int32_t Company::add_restaurant(Restaurant* r) {
    const int32_t id = restaurants().add(r);
    auto* const a = static_cast<AdCampaign*>(host().allocate(AdCampaign::kBytes));
    a->create();
    a->set_kind(AdCampaign::Kind::Restaurant);
    a->restaurant() = id;
    campaigns().add(a);
    return id;
}
void Company::remove_restaurant(Restaurant* r) {
    give_up_jobs_at(game(), r->building().get(), true, nullptr);
    for (int32_t i = campaigns().count - 1; i >= 0; --i)
        if (AdCampaign* const a = campaigns().at<AdCampaign>(i); a->restaurant() == r->number()) stop_advertising(a, true);
    restaurants().remove_item(address_of(r));
    for (Warehouse* w : items<Warehouse>(warehouses())) w->remove_customer(*r);
}
void Company::remove_warehouse(Warehouse* w) { warehouses().remove_item(address_of(w)); }

int32_t Company::restaurants_in(int32_t city) {
    int32_t n = 0;
    for (Restaurant* r : items<Restaurant>(restaurants())) n += r->city() == city;
    return n;
}
int32_t Company::built_restaurants() {
    int32_t n = 0;
    for (Restaurant* r : items<Restaurant>(restaurants())) n += r->bought() != 0;
    return n;
}
Restaurant* Company::restaurant_nearest_to(Building* b) {
    Restaurant* nearest = nullptr;
    constexpr int32_t kFartherThanAny = 999'999'999;
    int32_t best = kFartherThanAny;
    const int32_t x = b->x(), y = b->y();
    for (Restaurant* r : items<Restaurant>(restaurants())) {
        const int32_t dx = x - r->building()->x(), dy = y - r->building()->y();
        if (const int32_t square = dx * dx + dy * dy; square < best) { best = square; nearest = r; }
    }
    return nearest;
}
void Company::menu_changed() { for (Restaurant* r : items<Restaurant>(restaurants())) r->menu_changed(); }

Warehouse* Company::warehouse_in(Building* b) {
    for (Warehouse* w : items<Warehouse>(warehouses())) if (w->building().get() == b) return w;
    return nullptr;
}
int32_t Company::position_of_warehouse(Warehouse* w) { return warehouses().position_of(address_of(w)); }
Warehouse* Company::warehouse_for(Restaurant* r) {
    for (Warehouse* w : items<Warehouse>(warehouses())) if (w->supplies(r->number())) return w;
    return nullptr;
}
void Company::supply_from(Restaurant* r, Warehouse* from) {
    for (Warehouse* w : items<Warehouse>(warehouses())) w->remove_customer(*r);
    from->add_customer(r->number());
    tell_window(game().page(), kPricesHaveChanged);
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
        const int32_t index = int32_t(supplier - city.suppliers());
        customers.clear();
        for (int32_t i = 0; i < kCompanies; ++i) if (Company* const c = game().company_or_none(i)) c->collect_warehouses(customers, index);
        price = float((double(customers.count) * supplier->rise_per_warehouse + 1.0f) * supplier->price);
        if (number() == game().own_player_company()) {
            if (Missions::supplier_of(game().missions().cheap_supplier()) == index) price = float(price * 0.5);
            if (Missions::supplier_of(game().missions().dear_supplier()) == index) price = float(price * 1.5);
        }
    }
    const float result = float((1.0f - double(leader()->talent(Talent::Purchaser)) * 0.03f) * (double(city.price_level()) * price));
    customers.destroy();
    return result;
}

AdCampaign* Company::advertising_of(int32_t restaurant) {
    for (AdCampaign* a : items<AdCampaign>(campaigns())) if (a->kind() == AdCampaign::Kind::Restaurant && a->restaurant() == restaurant) return a;
    return nullptr;
}
AdCampaign* Company::company_advertising() {
    for (AdCampaign* a : items<AdCampaign>(campaigns())) if (a->kind() == AdCampaign::Kind::Company) return a;
    return nullptr;
}
AdCampaign* Company::poster_on(Building* b) {
    for (AdCampaign* a : items<AdCampaign>(campaigns())) if (a->kind() == AdCampaign::Kind::Poster && a->place() == b->place()) return a;
    return nullptr;
}
void Company::stop_advertising(AdCampaign* a, bool remove) {
    if (a->running()) {
        City& city = game().played_city();
        if (a->kind() == AdCampaign::Kind::Poster) {
            Building* const b = city.building_at(a->place());
            Influence* const i = b->influence().get();
            i->advertising() = 0;
            i->medals() = 0;
            i->base() = 0;
            city.set_owner(*b, -1);
            city.show_poster(false, *b, *this);
        }
        // The original means the restaurant that the user looks at, whoever advertises. It crashes when there is none.
        if (Restaurant* const shown = game().shown_restaurant().get(); shown && a->kind() == AdCampaign::Kind::Restaurant) City::call_flyer_boy_home(*shown);
        a->start(false, number());
    }
    if (!remove && a->kind() != AdCampaign::Kind::Poster) return;
    campaigns().remove_item(address_of(a));
    host().destroy(a);
}
void Company::show_posters() {
    City& city = game().played_city();
    for (AdCampaign* a : items<AdCampaign>(campaigns())) {
        if (!a->running() || a->kind() != AdCampaign::Kind::Poster) continue;
        if (Building* const b = city.building_at(a->place())) city.show_poster(true, *b, *this);
    }
}
} // namespace pc2::sim
