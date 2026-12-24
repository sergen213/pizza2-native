#pragma once
#include "sim/clock.h"
#include "sim/list.h"

namespace pc2::sim {
struct City;
struct Company;
struct Ingredient;
struct Lock;
struct Player;
constexpr int32_t kCompanies = 6, kIngredients = 86;

// The running game.
struct Game : Object {
    List& cities() { return field<List>(0x04); }
    List& staff() { return field<List>(0x20); }                                 // everybody who is or can be employed
    List& people() { return field<List>(0x3c); }
    List& cars() { return field<List>(0x58); }
    Clock& clock() { return *reinterpret_cast<Clock*>(field<Ptr<std::byte>>(0x94).get() + 4); } // behind a vtable
    Object& pizza_view() { return *field<Ptr<Object>>(0xa0); }
    Ptr<Ingredient>& ingredient(int32_t number) { return field<Ptr<Ingredient>>(0xa8 + size_t(number) * 4); }
    Ptr<Company>& company(int32_t number) { return field<Ptr<Company>>(0x200 + size_t(number) * 4); }
    Ptr<Player>& player(int32_t number) { return field<Ptr<Player>>(0x224 + size_t(number) * 4); }
    Lock& figures_lock() { return *field<Ptr<Lock>>(0x240); }
    Lock& drawing_lock() { return *field<Ptr<Lock>>(0x244); }
    int32_t& current_city() { return field<int32_t>(0x2f4); }                   // id
    int32_t& ring_half(int32_t ring) { return field<int32_t>(0x388 + size_t(ring) * 0x140); } // places on half a ring of a pizza

    Company* company_or_none(int32_t number) { return number < 0 || number >= kCompanies ? nullptr : company(number).get(); }
    City* city(int32_t id) { return cities().at<City>(id); }
};
Game& game();
void set_game_slot(const Ptr<Game>*);   // where the pointer to the running game is
} // namespace pc2::sim
