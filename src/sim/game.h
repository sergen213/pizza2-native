#pragma once
#include "sim/city.h"
#include "sim/clock.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/furniture.h"
#include "sim/list.h"
#include "sim/object.h"
#include "sim/person.h"
#include "sim/player.h"

namespace pc2::sim {
struct Restaurant;
struct Ingredient : Object {
    double& price() { return field<double>(0xc0); }         // of 1000 grams
};
constexpr int kIngredients = 86, kCompanies = 6, kGuestTypes = 8;

// The current game.
struct Game : Object {
    List& cities() { return field<List>(0x04); }
    List& employees() { return field<List>(0x20); }
    List& people() { return field<List>(0x3c); }
    List& furniture_types() { return field<List>(0x74); }
    Clock& clock() { return *from_address<Clock>(field<uint32_t>(0x94) + 4); }     // behind a vtable
    Ptr<Restaurant>& shown_restaurant() { return field<Ptr<Restaurant>>(0x9c); }
    Ingredient& ingredient(int i) { return *field<Ptr<Ingredient>>(size_t(0xa8 + i * 4)); }
    Company* company(int i) { return i < 0 || i >= kCompanies ? nullptr : field<Ptr<Company>>(size_t(0x200 + i * 4)).get(); }
    Ptr<Person>& shown_person() { return field<Ptr<Person>>(0x21c); }
    Ptr<Furniture>& shown_furniture() { return field<Ptr<Furniture>>(0x220); }
    Player* player(int i) { return field<Ptr<Player>>(size_t(0x224 + i * 4)).get(); }
    void* map_lock() { return from_address<void>(field<uint32_t>(0x240)); }
    void* sprite_lock() { return from_address<void>(field<uint32_t>(0x244)); }
    int32_t& loading() { return field<int32_t>(0x258); }    // the views must not be touched
    int32_t& view() { return field<int32_t>(0x290); }
    int32_t& user() { return field<int32_t>(0x2f0); }       // player who sits at this computer
    int32_t& city_number() { return field<int32_t>(0x2f4); }
    Ptr<Map>& shown_map() { return field<Ptr<Map>>(0x2fc); }
    int32_t& ticks_of_slot() { return field<int32_t>(0x340); }  // of the running three hours

    City* city(int i) { return cities().at<City>(i); }
    Person* person_of(Employee& e) { return people().at<Person>(e.person()); }
    int user_company() { Player* const p = player(user()); return p ? p->company() : -1; }
    int three_hours() { return clock().hour / 3; }          // 0..7
    FurnitureType* type_of(Furniture& f) { return furniture_types().at<FurnitureType>(f.type()); }
    FurnitureKind kind_of(Furniture& f) { FurnitureType* const t = type_of(f); return t ? FurnitureKind(uint8_t(t->kind())) : FurnitureKind::None; }
};
} // namespace pc2::sim
