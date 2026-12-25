#pragma once
#include "sim/clock.h"
#include "sim/list.h"

namespace pc2::sim {
namespace gui { struct Window; }
struct AnimationSet;
struct Building;
struct City;
struct Company;
struct Furniture;
struct Ingredient;
struct Lock;
struct Map;
struct Person;
struct Player;
struct Restaurant;
struct Rivals;
constexpr int32_t kCompanies = 6, kIngredients = 86;

// The running game.
struct Game : Object {
    List& cities() { return field<List>(0x04); }
    List& staff() { return field<List>(0x20); }                                 // everybody who is or can be employed
    List& people() { return field<List>(0x3c); }
    List& cars() { return field<List>(0x58); }
    List& furniture_types() { return field<List>(0x74); }
    Ptr<Rivals>& rivals() { return field<Ptr<Rivals>>(0x90); }                  // the computer players
    Clock& clock() { return *reinterpret_cast<Clock*>(field<Ptr<std::byte>>(0x94).get() + 4); } // behind a vtable
    Ptr<Restaurant>& shown_restaurant() { return field<Ptr<Restaurant>>(0x9c); }
    Object& pizza_view() { return *field<Ptr<Object>>(0xa0); }
    Ptr<Ingredient>& ingredient(int32_t number) { return field<Ptr<Ingredient>>(0xa8 + size_t(number) * 4); }
    AnimationSet& building_symbols() { return *field<Ptr<AnimationSet>>(0xa4); } // for the small map
    Ptr<Company>& company(int32_t number) { return field<Ptr<Company>>(0x200 + size_t(number) * 4); }
    Ptr<Building>& shown_building() { return field<Ptr<Building>>(0x218); }
    Ptr<Person>& shown_person() { return field<Ptr<Person>>(0x21c); }
    Ptr<Furniture>& shown_furniture() { return field<Ptr<Furniture>>(0x220); }
    Ptr<Player>& player(int32_t number) { return field<Ptr<Player>>(0x224 + size_t(number) * 4); }
    Lock& rivals_lock() { return *field<Ptr<Lock>>(0x23c); }                    // for rivals_act()
    Lock& figures_lock() { return *field<Ptr<Lock>>(0x240); }
    Lock& drawing_lock() { return *field<Ptr<Lock>>(0x244); }
    Lock& map_lock() { return *field<Ptr<Lock>>(0x248); }
    int32_t& rivals_act() { return field<int32_t>(0x250); }                     // a computer player is changing the game: others wait
    int32_t& loading() { return field<int32_t>(0x258); }                        // the views must not be touched
    Ptr<gui::Window>& main_window() { return field<Ptr<gui::Window>>(0x25c); }
    Ptr<gui::Window>& tabs() { return field<Ptr<gui::Window>>(0x260); }         // of the pages
    Ptr<gui::Window>& page() { return field<Ptr<gui::Window>>(0x264); }
    Ptr<gui::Window>& dialog() { return field<Ptr<gui::Window>>(0x268); }       // over everything else; only one at a time
    int32_t& view() { return field<int32_t>(0x290); }
    int32_t& page_number(int32_t view) { return field<int32_t>(0x298 + size_t(view) * 4); } // the page that a view shows
    int32_t& last_page_number(int32_t view) { return field<int32_t>(0x2b8 + size_t(view) * 4); }
    int32_t& own_company() { return field<int32_t>(0x2ec); }                    // number
    int32_t& user() { return field<int32_t>(0x2f0); }                           // number of the player at this computer
    int32_t& current_city() { return field<int32_t>(0x2f4); }                   // id
    Ptr<Map>& shown_map() { return field<Ptr<Map>>(0x2fc); }
    int32_t& placed_column() { return field<int32_t>(0x348); }                  // where a piece of furniture would be put, -1: nowhere
    int32_t& placed_row() { return field<int32_t>(0x34c); }
    int32_t& can_be_placed() { return field<int32_t>(0x358); }
    int32_t& ticks_of_slot() { return field<int32_t>(0x340); }                  // of the running three hours
    int32_t& ring_half(int32_t ring) { return field<int32_t>(0x388 + size_t(ring) * 0x140); } // places on half a ring of a pizza
    int32_t& restarts_figures() { return field<int32_t>(0x150c); }              // after a pause, before they move again
    int32_t& small_map_number() { return field<int32_t>(0x2dac); }              // of its window
    int32_t& view_height() { return field<int32_t>(0x2da0); }                   // of the city: 0 near, 2 far

    Company* company_or_none(int32_t number) { return number < 0 || number >= kCompanies ? nullptr : company(number).get(); }
    int32_t three_hours() { return clock().hour / 3; }                          // 0..7
    City* city(int32_t id) { return cities().at<City>(id); }
    Person* person(int32_t id) { return people().at<Person>(id); }
    City& played_city() { return *city(current_city()); }
    bool is_own(const Company* c) { return c == company(own_company()).get(); }
    int32_t company_of(int32_t player);                                         // number, or -1
    int32_t own_player_company();                                               // number, or -1
    int32_t company_count();
    Player& player_of(Company&);
    Restaurant* restaurant(int32_t company, int32_t id);
    int32_t quarter() { return clock().days; }                                  // since the start: a played day is a quarter
};
Game& game();
bool has_game();                        // false in the main menu
void set_game_slot(const Ptr<Game>*);   // where the pointer to the running game is
} // namespace pc2::sim
