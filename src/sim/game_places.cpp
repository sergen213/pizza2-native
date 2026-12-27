// What else happens when a restaurant or warehouse is given up.
#include <algorithm>
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/game_ports.h"
#include "sim/game_windows.h"
#include "sim/gui_menu.h"
#include "sim/host.h"
#include "sim/lock.h"
#include "sim/map.h"
#include "sim/map_view.h"
#include "sim/restaurant.h"
#include "sim/sound.h"
#include "sim/warehouse.h"
#include "sim/window_events.h"
#include "sim/window_ports.h"

namespace pc2::sim {
// Its house can be rented again, or is a ruin when it was blown up.
void Game::remove_restaurant(Restaurant& r) {
    constexpr int32_t kNoStation = 19'101'910;                  // an odd mark of the original
    constexpr int32_t kPagesAboutRestaurants[] = {0x15, 0x1a}, kFirstPage = 1;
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
            if (!other) change_view(*this, CityView, 0);
        }
        shown_restaurant() = other;
        window_ports().sound().choose_music();
        if (view() == RestaurantView && other) {
            show_inside(*this, *other);
            tell_window(main_window(), kRestaurantIsGone);
        }
    }
    if (std::ranges::contains(kPagesAboutRestaurants, page_state()) && view() < RestaurantView) {
        close_page(*this);
        last_page_number(view()) = page_number(view());
        page_number(view()) = kFirstPage;
        window_ports().menu().show(int32_t(open_town_page(*this, true)));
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
    draw_small_map(*this);
    unlock();
    host().destroy(&r);
    town.map()->changed() = 1;
}
void Game::remove_warehouse(Warehouse& w) {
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
    if (shown_building().get() == &house && view() == CityView) tell_window(main_window(), kShowFirstPage2);
    host().destroy(&w);
    unlock();
}
} // namespace pc2::sim
