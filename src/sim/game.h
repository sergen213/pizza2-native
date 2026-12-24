#pragma once
#include "sim/city.h"
#include "sim/clock.h"
#include "sim/company.h"
#include "sim/lock.h"
#include "sim/person.h"
#include "sim/player.h"

namespace pc2::sim {
struct Ingredient;

struct Game : Object {
    static constexpr int kCompanies = 6, kPlanes = 7;
    List& cities() { return field<List>(0x04); }
    List& staff() { return field<List>(0x20); }                     // cooks and so on, employed or not
    List& persons() { return field<List>(0x3c); }                   // everybody on the map
    Clock& clock() { return field<Ptr<Object>>(0x94)->field<Clock>(4); }
    Ptr<Restaurant>& shown_restaurant() { return field<Ptr<Restaurant>>(0x9c); }
    Ptr<Ingredient>* ingredients() { return &field<Ptr<Ingredient>>(0xa8); }
    Ptr<Company>* companies() { return &field<Ptr<Company>>(0x200); }   // by number; 0: nobody
    Ptr<Player>* players() { return &field<Ptr<Player>>(0x224); }
    Lock& figures_lock() { return *field<Ptr<Lock>>(0x240); }       // figures and their maps
    Lock& drawing_lock() { return *field<Ptr<Lock>>(0x244); }
    Lock& animations_lock() { return *field<Ptr<Lock>>(0x248); }
    int32_t& own_company() { return field<int32_t>(0x2ec); }        // number
    int32_t& own_player() { return field<int32_t>(0x2f0); }
    int32_t& city_id() { return field<int32_t>(0x2f4); }            // of the city that is played
    enum class Border : int32_t { Top = 1, Bottom = 2, Right = 3, Left = 4 };
    Border& plane_from(int plane) { return field<Border>(0x36c + size_t(plane) * 4); }

    City& city() { return *cities().at<City>(city_id()); }
    Company* company(int32_t number) { return number < 0 || number >= kCompanies ? nullptr : companies()[number].get(); }
    bool is_own(const Company* c) { return c == companies()[own_company()].get(); }
    int32_t own_player_company();                                   // number, or -1
    Player& player_of(Company& c) { return *players()[c.player_number()]; }
    int32_t company_count();
    Restaurant* restaurant(int32_t company_number, int32_t id);
};
// The running game. Only valid while there is one.
Game& game();
void set_game_slot(Ptr<Game>&);                                     // the original's global variable
} // namespace pc2::sim
