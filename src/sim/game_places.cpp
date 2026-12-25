#include <algorithm>
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/game_ports.h"
#include "sim/lock.h"
#include "sim/map.h"
#include "sim/restaurant.h"
#include "sim/warehouse.h"

namespace pc2::sim {
// Its house can be rented again, or is a ruin when it was blown up.
void Game::remove_restaurant(Restaurant& r) {
    constexpr int32_t kNoStation = 19'101'910;                  // an odd mark of the original
    constexpr int32_t kPagesAboutRestaurants[] = {0x15, 0x1a}, kFirstPage = 1;
    GamePorts& ports = game_ports();
    const bool blown_up = r.pending_change() == Restaurant::BlowUp;
    Company& owner = *company_or_none(r.company());
    City& town = *city(r.city());
    Building& house = *r.building();
    const int32_t size = r.size();
    const int32_t picture = house.sprite_from(building_sprite::of_size(building_sprite::kEmptyRestaurant, size));
    lock(true);
    r.clear_room(blown_up);
    r.close_books();
    owner.remove_restaurant(&r);
    r.remove_all_stocks();
    if (shown_restaurant().get() == &r) {
        Restaurant* const other = owner.restaurants().count > 0 ? owner.restaurants().at<Restaurant>(0) : nullptr;
        if (view() == RestaurantView) {
            {
                const Locked l(figures_lock());
                shown_map() = nullptr;
            }
            if (!other) ports.show_city();
        }
        shown_restaurant() = other;
        ports.choose_music();
        if (view() == RestaurantView && other) {
            ports.show_restaurant(*other);
            ports.notify(GamePorts::Notice::RestaurantGone);
        }
    }
    if (std::ranges::contains(kPagesAboutRestaurants, page_state()) && view() < RestaurantView) {
        ports.close_info_window();
        last_page_number(view()) = page_number(view());
        page_number(view()) = kFirstPage;
        ports.open_page();
    }
    {
        const Locked l(figures_lock());
        if (blown_up) {
            house.type() = BuildingType::Ruin;
            house.for_sale() = house.for_rent() = 0;
            house.station() = kNoStation;
        } else house.change_to(BuildingType(int32_t(BuildingType::EmptyRestaurant) + size), picture);
        house.influence() = nullptr;
        town.set_owner(house, -1);
        house.premises() = -1;
        if (!blown_up) house.for_rent() = 1;
    }
    ports.redraw_small_map();
    unlock();
    ports.destroy(&r);
    town.map()->changed() = 1;
}
void Game::remove_warehouse(Warehouse& w) {
    GamePorts& ports = game_ports();
    Company& owner = *company_or_none(w.company());
    City& town = *city(w.city());
    Building& house = *w.building();
    const int32_t size = w.level();
    const int32_t picture = house.sprite_from(building_sprite::of_size(building_sprite::kEmptyWarehouse, size));
    lock(true);
    w.sell_stock();
    owner.remove_warehouse(&w);
    {
        const Locked l(figures_lock());
        house.change_to(BuildingType(int32_t(BuildingType::EmptyWarehouse) + size), picture);
        town.set_owner(house, -1);
        house.premises() = -1;
        house.for_rent() = 1;
        town.map()->changed() = 1;
    }
    if (shown_building().get() == &house && view() == CityView) ports.notify(GamePorts::Notice::WarehouseGone);
    ports.destroy(&w);
    unlock();
}
} // namespace pc2::sim
