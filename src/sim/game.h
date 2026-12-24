#pragma once
#include "sim/clock.h"
#include "sim/list.h"

namespace pc2::sim {
struct City;
struct Company;
struct Furniture;
struct Ingredient;
struct Lock;
struct Map;
struct Missions;
struct Person;
struct Player;
struct Restaurant;
constexpr int32_t kCompanies = 6, kIngredients = 86;

// The running game.
struct Game : Object {
    static constexpr int32_t kOutOfBusiness = 0x18;                             // a state of a computer player
    enum View : int32_t { CityView = 1, RestaurantView = 4, ResultsView = 5 };  // only those that game rules look at

    List& cities() { return field<List>(0x04); }
    List& staff() { return field<List>(0x20); }                                 // everybody who is or can be employed
    List& people() { return field<List>(0x3c); }
    List& cars() { return field<List>(0x58); }
    List& furniture_types() { return field<List>(0x74); }
    Ptr<Object>& computer_players() { return field<Ptr<Object>>(0x90); }
    Clock& clock() { return *reinterpret_cast<Clock*>(field<Ptr<std::byte>>(0x94).get() + 4); } // behind a vtable
    Ptr<Restaurant>& shown_restaurant() { return field<Ptr<Restaurant>>(0x9c); }
    Object& pizza_view() { return *field<Ptr<Object>>(0xa0); }
    Ptr<Ingredient>& ingredient(int32_t number) { return field<Ptr<Ingredient>>(0xa8 + size_t(number) * 4); }
    Ptr<Company>& company(int32_t number) { return field<Ptr<Company>>(0x200 + size_t(number) * 4); }   // nullptr: nobody
    Ptr<Person>& shown_person() { return field<Ptr<Person>>(0x21c); }
    Ptr<Furniture>& shown_furniture() { return field<Ptr<Furniture>>(0x220); }
    Ptr<Player>& player(int32_t number) { return field<Ptr<Player>>(0x224 + size_t(number) * 4); }
    Lock& figures_lock() { return *field<Ptr<Lock>>(0x240); }
    Lock& drawing_lock() { return *field<Ptr<Lock>>(0x244); }
    int32_t& loading() { return field<int32_t>(0x258); }                        // the views must not be touched
    int32_t& view() { return field<int32_t>(0x290); }
    int32_t& own_company() { return field<int32_t>(0x2ec); }                    // number
    int32_t& user() { return field<int32_t>(0x2f0); }                           // number of the player at this computer
    int32_t& current_city() { return field<int32_t>(0x2f4); }                   // id
    Ptr<Map>& shown_map() { return field<Ptr<Map>>(0x2fc); }
    int32_t& ticks_of_slot() { return field<int32_t>(0x340); }                  // of the running three hours
    int32_t& ring_half(int32_t ring) { return field<int32_t>(0x388 + size_t(ring) * 0x140); } // places on half a ring of a pizza

    Company* company_or_none(int32_t number) { return number < 0 || number >= kCompanies ? nullptr : company(number).get(); }
    int32_t three_hours() { return clock().hour / 3; }                          // 0..7
    City* city(int32_t id) { return cities().at<City>(id); }
    City& city() { return *city(current_city()); }                              // the one that is played
    Person* person(int32_t id) { return people().at<Person>(id); }
    bool is_own(const Company* c) { return c == company(own_company()).get(); }
    int32_t user_company();                                                     // number, or -1
    Missions& missions();                                                       // of the first player
    int32_t& computer_player_state(int32_t player) { return computer_players()->field<int32_t>(0x12c + size_t(player) * 0x168); }
    int32_t quarter() { return clock().days; }                                  // since the start: a played day is a quarter
};
Game& game();
void set_game_slot(const Ptr<Game>*);   // where the pointer to the running game is
} // namespace pc2::sim
