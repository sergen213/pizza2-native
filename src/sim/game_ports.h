#pragma once
#include <cstdint>

namespace pc2::sim {
struct Building;
struct City;
struct Map;
struct Object;
struct Person;
struct Player;
struct Recipe;
struct Restaurant;
template <class T> struct Ptr;
class Reader;
class Writer;

// What the game object needs from parts that are not native yet, and from the program around it.
class GamePorts {
public:
    enum class Thread { Windows, ComputerPlayers, Figures };
    enum class Notice { HourPassed, DayPassed, PersonGone, RestaurantGone, WarehouseGone };
    virtual void notify(Notice) = 0;                            // redraws views that are open
    virtual void destroy(Object*) = 0;                          // through its virtual destructor; nullptr is allowed

    // Threads and time
    virtual Thread thread() = 0;                                // the calling one
    virtual void sleep(uint32_t ms) = 0;
    virtual bool computer_players_plan() = 0;                   // a round of them has not ended yet
    virtual void stop_computer_players() = 0;
    virtual void wake_computer_players() = 0;
    virtual void show_clock() = 0;
    virtual void restart_figures() = 0;                         // the time of the pause does not count

    // Steps and hours
    virtual void move_people(int32_t phase) = 0;
    virtual void move_cars() = 0;                               // those that stand still
    virtual void play_sounds_of(int32_t hour, int32_t minute) = 0;
    virtual void pass_hour(City&, int32_t hour) = 0;
    virtual void pass_hour(Player&, int32_t hour, int32_t quarter, int32_t year) = 0;
    virtual void pass_day(City&, bool year_ends) = 0;
    virtual void computer_players_hour() = 0;
    virtual bool is_away(Person&) = 0;                          // for example in prison
    virtual bool is_finished(Person&) = 0;                      // can be deleted; he leaves his house then
    virtual void strike_off(City&, Person&) = 0;                // from the lists of all houses
    virtual Restaurant* best_restaurant(City&, int32_t group) = 0;
    virtual void visit(Person&, Building&) = 0;
    virtual void celebrity_visits_user(Restaurant&) = 0;        // news, and missions that asked for it

    // Views
    virtual void choose_music() = 0;
    virtual void show_restaurant(Restaurant&) = 0;
    virtual void show_city() = 0;
    virtual void close_info_window() = 0;
    virtual void open_page() = 0;                               // of the present view
    virtual void redraw_house(City&, Building&) = 0;
    virtual void redraw_small_map() = 0;

    // Saved games
    virtual int32_t& save_version() = 0;                        // of the game that is being loaded
    virtual void* settings() = 0;
    static constexpr uint32_t kSettingsBytes = 0x5b8;
    virtual int32_t position(Reader&) = 0;
    virtual int32_t position(Writer&) = 0;
    virtual void go_to(Writer&, int32_t position) = 0;
    virtual bool has_failed(Reader&) = 0;
    virtual void show_progress(int32_t percent) = 0;
    virtual void save_pages(Writer&) = 0;                       // what the user has chosen on them
    virtual void load_pages(Reader&) = 0;
    virtual void save_clock(Writer&) = 0;
    virtual void load_clock(Reader&) = 0;
    virtual void save_news(Writer&) = 0;
    virtual void load_news(Reader&) = 0;
    virtual void clear_news() = 0;
    virtual void save(City&, Writer&) = 0;
    virtual void save(Person&, Writer&) = 0;
    virtual void save(Player&, Writer&) = 0;
    virtual void save_computer_players(Writer&) = 0;
    virtual City* load_city(Reader&) = 0;
    virtual Person* load_person(Reader&) = 0;
    virtual Player* load_player(Reader&) = 0;
    virtual void load_computer_players(Reader&) = 0;
    virtual void finish_computer_players() = 0;                 // after everything else is loaded
    virtual void finish_visitors(City&) = 0;
    virtual void show_labels() = 0;                             // of the houses
    virtual bool clear_labels() = 0;                            // false: the window of the map has no map
    virtual void show_tasks() = 0;                              // of the running mission
    virtual void close_tasks() = 0;
    virtual void load_sounds() = 0;                             // of the city
    virtual Ptr<Recipe>& shown_recipe() = 0;

    // Files
    virtual void show_waiting(bool) = 0;                        // the hourglass
    virtual void write_now(char* date_and_time, void* system_time) = 0; // as text (if wanted) and as 16 bytes
    virtual Writer* create_save(bool automatic, int32_t number) = 0;    // also over a protected file; nullptr: impossible
    virtual bool close(Writer*) = 0;                            // true: everything was written
protected:
    ~GamePorts() = default;
};
GamePorts& game_ports();
void set_game_ports(GamePorts&);
} // namespace pc2::sim
