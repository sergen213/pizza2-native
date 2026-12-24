#pragma once
#include "sim/city.h"
#include "sim/clock.h"
#include "sim/company.h"
#include "sim/list.h"
#include "sim/lock.h"
#include "sim/person.h"
#include "sim/player.h"
#include "sim/settings.h"

namespace pc2::sim {
struct Building;
struct FurnitureType;
struct Ingredient;
struct Restaurant;
struct Rivals;

struct Game : Object {
    static constexpr int kCompanies = 6, kPlayers = 6, kIngredients = 86;
    enum class View : int32_t { City = 1, Restaurant = 4, Results = 5 };    // only those that game rules look at

    List& cities() { return field<List>(0x04); }
    List& persons() { return field<List>(0x3c); }                           // everybody on the map
    List& furniture_types() { return field<List>(0x74); }
    Ptr<Rivals>& rivals() { return field<Ptr<Rivals>>(0x90); }
    Clock& clock() { return field<Ptr<Object>>(0x94)->field<Clock>(4); }
    Ptr<Restaurant>& shown_restaurant() { return field<Ptr<Restaurant>>(0x9c); }
    Ptr<Ingredient>* ingredients() { return &field<Ptr<Ingredient>>(0xa8); }
    Ptr<Company>* companies() { return &field<Ptr<Company>>(0x200); }       // by number; 0: nobody
    Ptr<Building>& shown_building() { return field<Ptr<Building>>(0x218); }
    Ptr<Player>* players() { return &field<Ptr<Player>>(0x224); }
    Ptr<Lock>& rivals_lock() { return field<Ptr<Lock>>(0x23c); }            // for rivals_act()
    int32_t& rivals_act() { return field<int32_t>(0x250); }                 // a computer player is changing the game: others wait
    View& view() { return field<View>(0x290); }
    int32_t& own_company() { return field<int32_t>(0x2ec); }                // number
    int32_t& own_player() { return field<int32_t>(0x2f0); }
    int32_t& current_city() { return field<int32_t>(0x2f4); }               // of the city that is played

    City& city() { return *cities().at<City>(current_city()); }
    City& city(int32_t id) { return *cities().at<City>(id); }
    Person* person(int32_t id) { return persons().at<Person>(id); }
    Company* company(int32_t number) { return number < 0 || number >= kCompanies ? nullptr : companies()[number].get(); }
    bool is_own(const Company* c) { return c == companies()[own_company()].get(); }
    int32_t company_of(int32_t player) { Player* const p = players()[player].get(); return p ? p->company() : -1; }
    int32_t own_player_company() { return company_of(own_player()); }       // number, or -1
    int32_t company_count() {
        int32_t n = 0;
        for (int i = 0; i < kCompanies; ++i) n += bool(companies()[i]);
        return n;
    }
    int32_t quarter() { return clock().days; }                              // since the start: a played day is a quarter
};
// The running game. Only valid while there is one.
Game& game();
void set_game_slot(const Ptr<Game>*);                                       // where the pointer to the running game is
} // namespace pc2::sim
