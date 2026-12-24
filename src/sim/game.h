#pragma once
#include "sim/city.h"
#include "sim/clock.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/lock.h"
#include "sim/restaurant.h"

namespace pc2::sim {
struct Person;
struct Ingredient;
struct Warehouse;
// What a mission asks for besides money.
struct Goals : Object {
    static constexpr int kSlots = 3;
    int32_t& goal(int slot) { return field<int32_t>(0x04 + size_t(slot) * 4); }
    int32_t& count(int goal_number) { return field<int32_t>(0x10 + size_t(goal_number) * 4); }
};
struct Player : Object {
    int32_t& company() { return field<int32_t>(0x08); }
    int32_t& crimes() { return field<int32_t>(0x38); }
    Ptr<Goals>& goals() { return field<Ptr<Goals>>(0xac); }
};

// The running game, owner of everything else.
struct Game : Object {
    List& cities() { return field<List>(0x04); }
    List& employees() { return field<List>(0x20); }
    List& people() { return field<List>(0x3c); }
    Ptr<std::byte>& clock_object() { return field<Ptr<std::byte>>(0x94); }
    Ptr<Restaurant>& shown_restaurant() { return field<Ptr<Restaurant>>(0x9c); }
    Ptr<Ingredient>& ingredient(int i) { return field<Ptr<Ingredient>>(0xa8 + size_t(i) * 4); }
    static constexpr int kCompanies = 6;
    Ptr<Company>& company_slot(int i) { return field<Ptr<Company>>(0x200 + size_t(i) * 4); }
    Ptr<Person>& followed_person() { return field<Ptr<Person>>(0x21c); }    // the one whose window is open
    Ptr<Player>& player(int i) { return field<Ptr<Player>>(0x224 + size_t(i) * 4); }
    Ptr<Lock>& figures_lock() { return field<Ptr<Lock>>(0x240); }           // figures and their maps
    Ptr<Lock>& drawing_lock() { return field<Ptr<Lock>>(0x244); }
    int32_t& own_player() { return field<int32_t>(0x2f0); }
    int32_t& own_city() { return field<int32_t>(0x2f4); }
    int32_t& people_left() { return field<int32_t>(0x368); }                // somebody has to be removed from the lists
    int32_t& person_window_outdated() { return field<int32_t>(0x2da8); }

    Clock& clock() { return *reinterpret_cast<Clock*>(clock_object().get() + 4); }
    int hours_played() { return int(clock().reserved); }                    // the clock leaves it alone, the hourly work counts it
    int time_zone() { return clock().hour / 3; }                            // 0..7
    City& city() { return *cities().at<City>(own_city()); }
    Company* company(int i) { return i < 0 || i >= kCompanies ? nullptr : company_slot(i).get(); }
    Player& player_of(Company& c) { return *player(c.player()); }
    int own_company() { Player* const p = player(own_player()).get(); return p ? p->company() : -1; }
    Restaurant* restaurant(int company_number, int id) { Company* const c = company(company_number); return c ? c->restaurants().at<Restaurant>(id) : nullptr; }
    Warehouse* warehouse(int company_number, int id) { Company* const c = company(company_number); return c ? c->warehouses().at<Warehouse>(id) : nullptr; }
    Restaurant* restaurant_in(Building& b) { return restaurant(b.company(), b.premises()); }
};
} // namespace pc2::sim
