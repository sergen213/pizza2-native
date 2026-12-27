// What houses, rents and building work cost.
#include "sim/city.h"
#include "sim/game.h"
#include "sim/game_people.h"
#include "sim/missions.h"
#include "sim/new_list.h"
#include "sim/player.h"
#include "sim/rounding.h"

namespace pc2::sim {
namespace {
template <class Test> List* select(City& c, Test test) {
    List* const found = new_list();
    for (int32_t i = 0; i < c.buildings().count; ++i) if (Building& b = *c.buildings().at<Building>(i); test(b)) found->add(&b);
    return found;
}
int32_t visits_planned(Building& b) {              // by guests, on all time zones of a day
    int32_t visits[Person::kTimeZones][kGuestGroups];
    return count_planned_visits(game(), b, visits);
}
// The surcharge. The less the mayor likes a company, the more it pays; with 60 percent of his favour the amount itself comes on top.
double mayor_surcharge(double amount, int32_t favour) { return amount * ((60.0f - double(favour)) * 0.005f + 1.0f); }
double location_factor(const City::Neighbourhood& n) {
    const double factor = n.residences * 0.1 + n.others * 0.25 + 1.0;
    return n.has_station ? factor * 1.75 : factor;
}
// What missions left behind, for the player only.
double price_factor(Missions& m, Work w) {
    const auto choose = [](bool free, bool half, bool dear) { return free ? 0.0 : half ? 0.5 : dear ? 1.5 : 1.0; };
    switch (w) {
    case Work::Restaurant: return choose(m.free_restaurant(), m.cheap_restaurant(), m.dear_restaurant());
    case Work::Warehouse: return choose(m.free_warehouse(), false, m.dear_warehouse());
    case Work::Headquarters: return choose(m.free_headquarters(), m.cheap_headquarters(), m.dear_headquarters());
    case Work::PoliceStation: case Work::OtherBuilding: case Work::Change: case Work::Demolition: break;
    }
    return 1.0;
}
} // namespace

List* City::buildings_of(BuildingType t, Building* except, bool for_sale) {
    return select(*this, [&](Building& b) {
        return (b.type() == t || t == BuildingType::Any) && (!for_sale || b.can_be_bought()) && &b != except && b.facing() != -1;
    });
}
List* City::phoning_buildings() {
    Map& shown = *game().city(game().current_city())->map();
    return select(*this, [&](Building& b) { return b.has_signs(shown, Building::kPhone); });
}
List* City::empty_restaurants() {
    return select(*this, [](Building& b) { return b.type() >= BuildingType::EmptyRestaurant && b.type() <= BuildingType::EmptyRestaurant3; });
}
List* City::empty_warehouses() {
    return select(*this, [](Building& b) { return b.type() >= BuildingType::EmptyWarehouse && b.type() <= BuildingType::EmptyWarehouse3; });
}

City::Neighbourhood City::neighbourhood(Building& centre) {
    constexpr int32_t kRadius = 600;            // on the map, where a step down is twice as far as one to the side
    Neighbourhood n;
    const int32_t x = centre.x(), y = centre.y();
    for (int32_t i = 0; i < buildings().count; ++i) {
        Building& b = *buildings().at<Building>(i);
        const int32_t dx = x - b.x(), dy = y - b.y();
        if (dx * dx + dy * dy * 4 >= kRadius * kRadius) continue;
        if (b.type() == BuildingType::Residence) ++n.residences;
        else if (b.type() == BuildingType::UndergroundStation) n.has_station = true;
        else if (b.facing() != -1) ++n.others;
    }
    return n;
}
static constexpr double kLocationValue = 5000;               // times the factor of the neighbourhood
City::Quote City::quote(Building& house, Work w, int32_t company) {
    constexpr int32_t kRestaurantRent[] = {300, 600, 1200}, kWarehouseRent[] = {200, 400, 800}; // by size
    Quote quote;
    int32_t rent = 0;                           // 0: only by purchase
    switch (w) {
    case Work::Restaurant:
        if (house.looks_like_empty_restaurant()) rent = kRestaurantRent[house.size_by_sprite()];
        else quote.conversion = 5000;
        break;
    case Work::Warehouse:
        if (house.looks_like_empty_warehouse()) rent = kWarehouseRent[house.size_by_sprite()];
        else quote.conversion = 4000;
        break;
    case Work::PoliceStation: quote.conversion = 6000; break;
    case Work::OtherBuilding: case Work::Change: case Work::Demolition: break;
    case Work::Headquarters: quote.conversion = 3000; break;
    }
    const Neighbourhood n = neighbourhood(house);
    quote.has_station = n.has_station;
    double location = location_factor(n);
    const bool is_player = company == game().own_player_company();
    const int32_t favour = mayor_favour()[company];
    const auto dearer = [&](int32_t amount) { return amount + truncate(mayor_surcharge(amount, favour)); };

    if (!rent && house.can_be_bought()) {
        int32_t value = 0;
        if (w == Work::PoliceStation) location = 0;
        else value = (visits_planned(house) + 6) * house.price() / 20;
        value += truncate(location * kLocationValue);
        quote.conversion = truncate(double(quote.conversion) * price_level());
        quote.price = dearer(truncate(double(value) * price_level())) + quote.conversion;
        if (is_player) {
            const double factor = price_factor(*game().player(0)->missions(), w);
            quote.price = truncate(quote.price * factor);
            quote.conversion = truncate(quote.conversion * factor);
        }
    }
    if (rent && house.for_rent()) {
        quote.rent = dearer(truncate(double(truncate(rent * location)) * rents()));
        if (is_player) {
            Missions& m = *game().player(0)->missions();
            if (m.no_rent()) quote.rent = 0;
            else if (m.half_rent()) quote.rent /= 2;
            else if (m.dear_rent()) quote.rent = half_as_much_again(quote.rent);
        }
    }
    return quote;
}
int32_t City::resale_value(Building& b, int32_t size) {
    constexpr float kKept[] = {0.7f, 0.75f, 0.8f};
    constexpr int32_t kUsualPrice = 1000;                             // instead of the price of this house
    const double value = ((visits_planned(b) + 6) * kUsualPrice / 20 + location_factor(neighbourhood(b)) * kLocationValue) * price_level();
    const double all = value + truncate(mayor_surcharge(value, mayor_favour()[b.company()]));
    return truncate(size >= 0 && size < 3 ? all * kKept[size] : all);
}
int32_t City::extension_cost(Work w, int32_t level) {
    const auto cost = [&](float amount) { return truncate(double(amount) * price_level()); };
    switch (w) {
    case Work::Restaurant: return cost(level == 0 ? 2000 : level == 1 ? 3000 : 0);
    case Work::Warehouse: return cost(level == 0 ? 1000 : level == 1 ? 2000 : 0);
    case Work::Headquarters: return cost(level >= 1 && level <= 5 ? float(10'000 + level * 10'000) : 0);
    case Work::PoliceStation: case Work::OtherBuilding: case Work::Change: case Work::Demolition: break;
    }
    return cost(0);
}
} // namespace pc2::sim
