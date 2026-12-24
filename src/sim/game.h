#pragma once
#include "sim/city.h"
#include "sim/clock.h"
#include "sim/company.h"
#include "sim/list.h"
#include "sim/player.h"
#include "sim/restaurant.h"
#include "sim/warehouse.h"

namespace pc2::sim {
struct Ingredient;
struct Lock;
struct Person;
constexpr int32_t kCompanies = 6, kIngredients = 86;

// The running game.
struct Game : Object {
    List& cities() { return field<List>(0x04); }
    List& staff() { return field<List>(0x20); }                                 // everybody who is or can be employed
    List& people() { return field<List>(0x3c); }
    List& cars() { return field<List>(0x58); }
    Clock& clock() { return *reinterpret_cast<Clock*>(field<Ptr<std::byte>>(0x94).get() + 4); } // behind a vtable
    Ptr<Restaurant>& shown_restaurant() { return field<Ptr<Restaurant>>(0x9c); }
    Object& pizza_view() { return *field<Ptr<Object>>(0xa0); }
    Ptr<Ingredient>& ingredient(int32_t number) { return field<Ptr<Ingredient>>(0xa8 + size_t(number) * 4); }
    Ptr<Company>& company(int32_t number) { return field<Ptr<Company>>(0x200 + size_t(number) * 4); }
    Ptr<Person>& followed_person() { return field<Ptr<Person>>(0x21c); }        // the one whose window is open
    Ptr<Player>& player(int32_t number) { return field<Ptr<Player>>(0x224 + size_t(number) * 4); }
    Lock& figures_lock() { return *field<Ptr<Lock>>(0x240); }
    Lock& drawing_lock() { return *field<Ptr<Lock>>(0x244); }
    int32_t& own_player() { return field<int32_t>(0x2f0); }
    int32_t& current_city() { return field<int32_t>(0x2f4); }                   // id
    int32_t& people_left() { return field<int32_t>(0x368); }                    // somebody has to be removed from the lists
    int32_t& ring_half(int32_t ring) { return field<int32_t>(0x388 + size_t(ring) * 0x140); } // places on half a ring of a pizza
    int32_t& person_window_outdated() { return field<int32_t>(0x2da8); }

    Company* company_or_none(int32_t number) { return number < 0 || number >= kCompanies ? nullptr : company(number).get(); }
    City* city(int32_t id) { return cities().at<City>(id); }
    City& own_city() { return *city(current_city()); }
    int32_t own_company() { Player* const p = player(own_player()).get(); return p ? p->company() : -1; }
    Player& player_of(Company& c) { return *player(c.player()); }
    Restaurant* restaurant(int32_t of, int32_t id) { Company* const c = company_or_none(of); return c ? c->restaurants().at<Restaurant>(id) : nullptr; }
    Warehouse* warehouse(int32_t of, int32_t id) { Company* const c = company_or_none(of); return c ? c->warehouses().at<Warehouse>(id) : nullptr; }
    Restaurant* restaurant_in(Building& b) { return restaurant(b.company(), b.premises()); }
    int32_t hours_played() { return int32_t(clock().reserved); }                // the clock leaves it alone, the hourly work counts it
    int32_t time_zone() { return clock().hour / 3; }                            // 0..7
};
Game& game();
void set_game_slot(const Ptr<Game>*);   // where the pointer to the running game is
} // namespace pc2::sim
