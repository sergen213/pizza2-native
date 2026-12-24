#pragma once
#include "sim/clock.h"
#include "sim/list.h"

namespace pc2::sim {
struct City;
struct Company;
struct Ingredient;
struct Missions;
struct Person;
struct Player;
struct Restaurant;

struct Game : Object {
    static constexpr int kCompanies = 6, kIngredients = 86;
    static constexpr int32_t kOutOfBusiness = 0x18;                         // a state of a computer player
    enum class View : int32_t { City = 1, Restaurant = 4, Results = 5 };    // only those that game rules look at

    List& cities() { return field<List>(0x04); }
    List& staff() { return field<List>(0x20); }                             // cooks and so on, employed or not
    List& persons() { return field<List>(0x3c); }                           // everybody on the map
    List& cars() { return field<List>(0x58); }
    List& furniture_types() { return field<List>(0x74); }
    Ptr<Object>& computer_players() { return field<Ptr<Object>>(0x90); }
    Clock& clock() { return field<Ptr<Object>>(0x94)->field<Clock>(4); }
    Ptr<Restaurant>& shown_restaurant() { return field<Ptr<Restaurant>>(0x9c); }
    Ptr<Ingredient>* ingredients() { return &field<Ptr<Ingredient>>(0xa8); }
    Ptr<Company>* companies() { return &field<Ptr<Company>>(0x200); }       // by number; 0: nobody
    Ptr<Player>* players() { return &field<Ptr<Player>>(0x224); }
    int32_t& busy() { return field<int32_t>(0x258); }                       // the money display and pages wait until 0
    View& view() { return field<View>(0x290); }
    int32_t& own_company() { return field<int32_t>(0x2ec); }                // number
    int32_t& own_player() { return field<int32_t>(0x2f0); }
    int32_t& current_city() { return field<int32_t>(0x2f4); }                    // of the city that is played

    City& city() { return *cities().at<City>(current_city()); }
    Person* person(int32_t id) { return persons().at<Person>(id); }
    Company* company(int32_t number) { return number < 0 || number >= kCompanies ? nullptr : companies()[number].get(); }   // 0x488be0
    bool is_own(const Company* c) { return c == companies()[own_company()].get(); }
    int32_t own_player_company();                                           // number, or -1; 0x482820
    Missions& missions();                                                   // of the first player
    int32_t& computer_player_state(int32_t player) { return computer_players()->field<int32_t>(0x12c + size_t(player) * 0x168); }
    int32_t quarter() { return clock().days; }                              // since the start: a played day is a quarter
};
// The running game. Only valid while there is one.
Game& game();
void set_game_slot(const Ptr<Game>*);                                       // where the pointer to the running game is
} // namespace pc2::sim
