#pragma once
// The whole game: towns, people, players, windows and the state of the views.
#include "sim/clock.h"
#include "sim/image.h"
#include "sim/list.h"
#include "sim/timers.h"

namespace pc2::sim {
namespace gui { struct Window; }
struct AnimationSet;
struct Building;
struct City;
struct Company;
struct Furniture;
struct Ingredient;
struct Lock;
struct Messages;
struct NumberDisplay;
struct Map;
struct Missions;
struct NumberDisplay;
struct Person;
struct Picture;
struct Player;
struct Recipe;
struct Restaurant;
struct Rivals;
struct Warehouse;
class Reader;
class Writer;
constexpr int32_t kCompanies = 6, kIngredients = 86;

// The running game.
struct Game : Object {
    enum View : int32_t { CityView = 1, HeadquartersView = 2, OfficeView = 3, RestaurantView = 4, PizzaView = 5, StatisticsView = 6, SystemView = 7 };

    List& cities() { return field<List>(0x04); }
    List& staff() { return field<List>(0x20); }                                 // everybody who is or can be employed
    List& people() { return field<List>(0x3c); }
    List& cars() { return field<List>(0x58); }
    List& furniture_types() { return field<List>(0x74); }
    Ptr<Rivals>& rivals() { return field<Ptr<Rivals>>(0x90); }                  // the computer players
    Ptr<Object>& clock_object() { return field<Ptr<Object>>(0x94); }
    Clock& clock() { return *reinterpret_cast<Clock*>(field<Ptr<std::byte>>(0x94).get() + 4); } // behind a vtable
    Ptr<Recipe>& shown_recipe() { return field<Ptr<Recipe>>(0x98); }
    Ptr<Restaurant>& shown_restaurant() { return field<Ptr<Restaurant>>(0x9c); }
    Ptr<Picture>& pizza_mask() { return field<Ptr<Picture>>(0xa0); }            // a picture of 8 bits that shows where the dough is
    Ptr<Ingredient>& ingredient(int32_t number) { return field<Ptr<Ingredient>>(0xa8 + size_t(number) * 4); }
    Ptr<AnimationSet>& building_symbols() { return field<Ptr<AnimationSet>>(0xa4); } // for the small map
    Ptr<Company>& company(int32_t number) { return field<Ptr<Company>>(0x200 + size_t(number) * 4); }   // nullptr: nobody
    Ptr<Building>& shown_building() { return field<Ptr<Building>>(0x218); }
    Ptr<Person>& shown_person() { return field<Ptr<Person>>(0x21c); }
    Ptr<Furniture>& shown_furniture() { return field<Ptr<Furniture>>(0x220); }
    Ptr<Player>& player(int32_t number) { return field<Ptr<Player>>(0x224 + size_t(number) * 4); }
    Ptr<Lock> (&locks())[4] { return field<Ptr<Lock>[4]>(0x23c); }              // the next four
    Lock& rivals_lock() { return *field<Ptr<Lock>>(0x23c); }                    // for the three flags at 0x24c, see lock()
    Lock& figures_lock() { return *field<Ptr<Lock>>(0x240); }
    Lock& drawing_lock() { return *field<Ptr<Lock>>(0x244); }
    Lock& map_lock() { return *field<Ptr<Lock>>(0x248); }
    // Who is changing the game at the moment; who wants to begin is at 0x2d10. See lock().
    Shared<int32_t>& windows_act() { return field<Shared<int32_t>>(0x24c); }
    Shared<int32_t>& rivals_act() { return field<Shared<int32_t>>(0x250); }                     // a computer player
    Shared<int32_t>& figures_act() { return field<Shared<int32_t>>(0x254); }
    int32_t& loading() { return field<int32_t>(0x258); }                        // the views must not be touched
    // The windows, see game_windows.h
    Ptr<gui::Window>& main_window() { return field<Ptr<gui::Window>>(0x25c); }
    Ptr<gui::Window>& tabs() { return field<Ptr<gui::Window>>(0x260); }         // of the pages
    Ptr<gui::Window>& page() { return field<Ptr<gui::Window>>(0x264); }
    Ptr<gui::Window>& dialog() { return field<Ptr<gui::Window>>(0x268); }       // over everything else; only one at a time
    Ptr<gui::Window>& tutorial() { return field<Ptr<gui::Window>>(0x26c); }
    Ptr<gui::Window>& dialog_owner() { return field<Ptr<gui::Window>>(0x270); } // gets the answer; null: the page
    int32_t& dialog_yes() { return field<int32_t>(0x274); }                     // Answer that it gets
    int32_t& dialog_no() { return field<int32_t>(0x278); }
    Ptr<List>& dialog_list() { return field<Ptr<List>>(0x27c); }                // of ListEntry; belongs to the dialog
    int32_t& dialog_position() { return field<int32_t>(0x280); }                // of the list: first line, at the end the chosen one
    int32_t& dialog_subject() { return field<int32_t>(0x284); }                 // what it is about: a letter, a town
    int32_t& dialog_value() { return field<int32_t>(0x288); }                   // of the chosen line
    Ptr<Building>& found_building() { return field<Ptr<Building>>(0x288); }     // the same, when the list was one of buildings
    int32_t& dialog_marked() { return field<int32_t>(0x28c); }                  // line of the list
    int32_t& view() { return field<int32_t>(0x290); }
    int32_t& page_number(int32_t view) { return field<int32_t>(0x298 + size_t(view) * 4); } // the page that a view shows
    int32_t& last_page_number(int32_t view) { return field<int32_t>(0x2b8 + size_t(view) * 4); }
    int32_t& page_state() { return field<int32_t>(0x2d8); }
    int32_t& next_view() { return field<int32_t>(0x2dc); }                      // the main loop changes to it
    int32_t& next_view_option() { return field<int32_t>(0x2e0); }
    int32_t& subject() { return field<int32_t>(0x2e4); }                        // sim::Subject that was clicked
    int32_t& glossary_topic() { return field<int32_t>(0x2e8); }
    int32_t& own_company() { return field<int32_t>(0x2ec); }                    // number
    int32_t& user() { return field<int32_t>(0x2f0); }                           // number of the player at this computer
    int32_t& current_city() { return field<int32_t>(0x2f4); }                   // id
    int32_t& unused_2f8() { return field<int32_t>(0x2f8); }                     // always 0, and saved
    Ptr<Map>& shown_map() { return field<Ptr<Map>>(0x2fc); }
    Ptr<Object>& background() { return field<Ptr<Object>>(0x300); }              // picture around a room
    Messages& messages() { return field<Messages>(0x304); }
    int32_t& ticks_of_slot() { return field<int32_t>(0x340); }                  // of the running three hours
    int32_t& placed_type() { return field<int32_t>(0x344); }                    // of furniture, -1: none
    int32_t& placed_column() { return field<int32_t>(0x348); }                  // where a piece of furniture would be put, -1: nowhere
    int32_t& placed_row() { return field<int32_t>(0x34c); }
    int32_t& shows_room() { return field<int32_t>(0x33c); }                     // the inside of a restaurant, not the town
    int32_t& placed_direction() { return field<int32_t>(0x350); }
    int32_t& placed_variant() { return field<int32_t>(0x354); }
    int32_t& can_be_placed() { return field<int32_t>(0x358); }
    int32_t& unused_360() { return field<int32_t>(0x360); }                     // always -1, and saved
    int32_t& unused_364() { return field<int32_t>(0x364); }                     // always 0, and saved
    int32_t& people_left() { return field<int32_t>(0x368); }                    // somebody has to be removed from the lists
    int32_t* plane_origins() { return &field<int32_t>(0x36c); }                 // by company, see PlaneOrigin
    int32_t& town_height() { return field<int32_t>(0x384); }                    // view_height() when the town is shown
    // Where an ingredient can lie on a pizza when somebody else than the user makes it. The two halves lie opposite to each other.
    struct Ring { int32_t half, padding; Point places[39]; };                   // half: places on it; the other half begins at kOpposite
    static constexpr int32_t kRings = 14, kOpposite = 16;
    Ring& ring(int32_t number) { return field<Ring>(0x388 + size_t(number) * sizeof(Ring)); }
    int32_t& ring_half(int32_t number) { return ring(number).half; }
    int32_t& restarts_figures() { return field<int32_t>(0x150c); }              // after a pause, before they move again
    uint8_t& goes_on() { return field<uint8_t>(0x2d94); }                       // the main loop ends without it
    int32_t& person_was_chosen() { return field<int32_t>(0x2da8); }
    int32_t& small_map_number() { return field<int32_t>(0x2dac); }              // number of its window
    int32_t& light(int32_t hour) { return field<int32_t>(0x2db0 + size_t(hour) * 4); } // 0 to 24
    int32_t& question_state() { return field<int32_t>(0x2e14); }
    int32_t& small_map_is_plain() { return field<int32_t>(0x2e18); }            // without the picture of the city
    int32_t& view_height() { return field<int32_t>(0x2da0); }                   // of the city: 0 near, 2 far

    // The life of the game: game_start.h
    uint8_t& shows_city() { return field<uint8_t>(0x294); }                      // also under the pages of the headquarters and the administration
    int32_t& ignores_click() { return field<int32_t>(0x35c); }                  // the next one, while furniture is being placed
    Timers& timers() { return field<Timers>(0x2d1c); }
    int32_t& unused_2d90() { return field<int32_t>(0x2d90); }                   // always -1, and saved
    int32_t& steps_timer() { return field<int32_t>(0x2d8c); }                   // number of the timer that moves the figures
    int32_t& drawing_timer() { return field<int32_t>(0x2da4); }
    enum class Drag : int32_t { None = 0, Map = 1, Glide = 2, SmallMap = 3 };
    Drag& drag() { return field<Drag>(0x2d98); }                                // what the mouse is moving
    Ptr<NumberDisplay>& money_display() { return field<Ptr<NumberDisplay>>(0x2d9c); }
    int32_t& memory_mb() { return field<int32_t>(0x2e1c); }                     // of the computer: too little limits the zoom
    int32_t& video_memory_mb() { return field<int32_t>(0x2e20); }
    int32_t& load_destroyed_it() { return field<int32_t>(0x2e24); }             // a damaged file, noticed after the old game was gone

    int32_t& paused() { return field<int32_t>(0x1508); }
    Shared<int32_t>& rivals_wait() { return field<Shared<int32_t>>(0x2d10); }
    Shared<int32_t>& windows_wait() { return field<Shared<int32_t>>(0x2d14); }
    Shared<int32_t>& figures_wait() { return field<Shared<int32_t>>(0x2d18); }

    Company* company_or_none(int32_t number) { return number < 0 || number >= kCompanies ? nullptr : company(number).get(); }
    int32_t three_hours() { return clock().hour / 3; }                          // 0..7
    City* city(int32_t id) { return cities().at<City>(id); }
    Person* person(int32_t id) { return people().at<Person>(id); }
    City& played_city() { return *city(current_city()); }
    bool is_own(const Company* c) { return c == company(own_company()).get(); }
    int32_t company_of(int32_t player);                                         // number, or -1
    int32_t own_player_company();                                               // number, or -1
    Missions& missions();                                                       // of the first player
    int32_t quarter() { return clock().days; }                                  // since the start: a played day is a quarter

    int32_t company_count();
    Player& player_of(Company&);
    Restaurant* restaurant(int32_t company, int32_t id);
    Warehouse* warehouse(int32_t company, int32_t id);
    Restaurant* restaurant_in(Building&);
    int32_t number_of(const Company*);                                          // -1: none of ours
    int32_t next_company(int32_t after, bool also_users);                       // -1: no more
    int32_t previous_company(int32_t before, bool also_users);
    int32_t count_people(int32_t role);                                         // kAll: everybody
    int32_t count_people_present(int32_t role, bool only_unemployed);           // without those who are in prison and the like
    int32_t restaurants_in(int32_t city, int32_t company);                      // kAll: the user's company
    List* ingredients_of(uint8_t kind);                                         // the caller deletes the list

    // --- The passing of time: game_time.cpp
    void step(int32_t& phase);                                                  // moves a fifth of the people: phase 0..4
    void end_hour();
    void end_day(bool year_ends);                                               // a played day is a quarter of the calendar
    void send_celebrities();                                                    // to the best restaurants, after a day
    void pause();
    void resume();
    // Three threads change the game: the windows, the computer players and the steps of the figures. lock() waits until the others
    // have finished their work. also_planning: until the computer players have finished their whole round as well.
    void lock(bool also_planning);
    void unlock();

    // --- Houses that are given up: game_places.cpp
    void remove_restaurant(Restaurant&);
    void remove_warehouse(Warehouse&);

    // --- Saved games: game_save.cpp
    enum class LoadStage { Begin, Version, Data, Staff, Cities, People, Cars, Players, Companies, ComputerPlayers, FileSize };
    void save(Writer&);
    bool load(Reader&, LoadStage& reached);                                     // false: the file is damaged
    bool save_to(const char* title, int32_t number);                            // without a title: one of the automatic saves
    void clear();                                                               // deletes everything
    void save_planes(Writer&);
    void load_planes(Reader&);
    void stop_planes();
};
Game& game();
bool has_game();                        // false in the main menu
void set_game_slot(const Ptr<Game>*);   // where the pointer to the running game is
} // namespace pc2::sim
