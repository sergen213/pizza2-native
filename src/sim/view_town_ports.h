#pragma once
// What the windows of the town, the headquarters, the options, the statistics and the glossary need: functions that are not native in
// this part yet, and what their pages remember.
#include <cstdint>
#include <string>
#include <vector>
#include "sim/account.h"
#include "sim/changed_area.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/missions.h"
#include "sim/object.h"
#include "sim/person.h"
#include "sim/settings.h"

namespace pc2::sim {
struct AdCampaign;
struct Building;
struct City;
struct Employee;
struct Map;
struct Recipe;
struct Restaurant;
struct Sprite;
struct SpriteLibrary;
struct Surface;
namespace gui { struct Font; struct Window; }

// The begin of a file with a saved game, for the lists.
struct SaveHead {
    struct Time { uint16_t year, month, weekday, day, hour, minute, second, ms; };
    char title[64], company[64], player[64];
    uint8_t companies, reserved[7];
    int32_t hour, minute, quarter, year;                    // of the game, quarter from 0
    Time saved_at;
    uint32_t unknown, magic;
    static constexpr uint32_t kMagic = 0x13738317;
};
static_assert(sizeof(SaveHead) == 0xf0);

enum class Trait : int32_t { Success, Strength, Health };   // of a company's henchmen, percent
// What happens in the graphs of a company: over the eight parts of a day, or over the quarters.
enum class CompanyGraph : int32_t { GuestsOfDay, SalesOfDay, CapacityOfDay, Guests, Sales, FixedCosts };

class TownViewPorts {
public:
    // Companies. year, quarter, kind and restaurant may be -1: all.
    static constexpr int32_t kAll = -1;
    virtual bool pay(Company&, Expense, float amount, bool only_with_cover) = 0;
    virtual double income(Company&, int32_t kind, int32_t year, int32_t quarter) = 0;
    virtual double expenses(Company&, int32_t kind, int32_t year, int32_t quarter) = 0;
    virtual double profit(Company&, int32_t year, int32_t quarter) = 0;             // of its own accounts
    virtual const char* account_name(Company&, int32_t kind, int32_t year, int32_t quarter) = 0; // of a restaurant that may be gone
    virtual int32_t restaurants_in(Company&, int32_t city) = 0;
    virtual double graph(Company&, CompanyGraph, int32_t line, int32_t time, Restaurant* only) = 0;
    virtual double highest(Company&, CompanyGraph, Restaurant* only) = 0;
    virtual int32_t recipes_on_menu(Company&) = 0;
    virtual Recipe* recipe_on_menu(Company&, int32_t position) = 0;
    virtual int32_t menu_position(Company&, Recipe&) = 0;
    virtual Recipe* most_sold(Company&, const uint8_t* groups, Restaurant*) = 0;
    virtual Recipe* best_earner(Company&, const uint8_t* groups, Restaurant*) = 0;
    virtual uint32_t recipe_colour(int32_t menu_position) = 0;
    // Guards and crime
    virtual int32_t trait(Company&, Role, Trait) = 0;
    virtual int32_t available(Company&, Role) = 0;
    virtual int32_t guards_of(Company&, Restaurant&) = 0;
    virtual int32_t guard_training_price(Company&) = 0;
    virtual int32_t thug_training_price(Company&) = 0;                              // these two: -1: not possible now
    virtual int32_t gangster_training_price(Company&) = 0;
    virtual bool buy_guard_training(Company&) = 0;
    virtual void train_thugs(Company&) = 0;
    virtual void train_gangsters(Company&) = 0;
    virtual void hire(Company&, int32_t person, Role) = 0;
    virtual void dismiss(Company&, int32_t person) = 0;
    virtual bool staff_report(Company&, Company* where, int32_t place, int32_t (&counts)[8], char* tasks) = 0;
    virtual int32_t first_target(Game&, int32_t& place, int32_t& company) = 0;      // of the user's people; returns how many there are
    virtual bool is_target(Game&, int32_t place, int32_t company) = 0;
    virtual void show_own_people(gui::Window&) = 0;                                 // part of the page of the syndicate
    virtual void start_protection(Company& payer, int32_t by) = 0;
    virtual void end_protection(Company& payer, int32_t by, int32_t ended_by) = 0;
    // Advertising
    virtual AdCampaign& company_advertising(Company&) = 0;
    virtual AdCampaign* advertising_of(Company&, int32_t restaurant) = 0;
    virtual void start(AdCampaign&, bool, int32_t company) = 0;
    virtual int32_t strength(AdCampaign&) = 0;
    virtual int32_t rating(AdCampaign&, int32_t company, int32_t group) = 0;
    virtual int32_t expected_effect(AdCampaign&, int32_t company) = 0;
    virtual int32_t bar_length(AdCampaign&, int32_t rating) = 0;
    // The game
    virtual void pause(Game&) = 0;
    virtual void resume(Game&) = 0;
    virtual int32_t own_restaurants_in(Game&, int32_t city) = 0;
    virtual int32_t company_before(Game&, int32_t number) = 0;                      // of the user's competitors; -1: none
    virtual int32_t company_after(Game&, int32_t number) = 0;
    virtual int32_t count_people(Game&, Role) = 0;
    virtual int32_t count_guests(Game&) = 0;                                        // who live in the city at the moment
    virtual void count_scores(Game&, Ptr<struct Score> (&now)[kCompanies]) = 0;     // new objects
    virtual void remember_player(Game&) = 0;                                        // for the next city of the campaign
    virtual void show_time(Game&, gui::Window*) = 0;                                // null: in the main window
    virtual void count_neighbours(Game&, Building&, int32_t radius, int32_t (&counts)[kGuestGroups]) = 0;
    virtual void show_neighbours(gui::Window&, int32_t id, const int32_t (&counts)[kGuestGroups]) = 0;
    virtual void show_building(gui::Window&, int32_t id, Building&) = 0;
    virtual void note(Missions&, int32_t what) = 0;                                 // something that a mission may ask for has begun
    virtual void check(Missions&, int32_t what) = 0;
    struct Picked { uint8_t kind; uint8_t reserved[3]; Ptr<Object> what; };         // kind 0: nothing, 1: a person, 2: a building
    virtual const Picked& pick(City&, int32_t x, int32_t y) = 0;                    // on the shown part of the map
    virtual int32_t select_building(Game&, Building&) = 0;                          // shows the page about it; returns what kind of page
    virtual void show_portrait(gui::Window&, int32_t id, Employee&) = 0;
    virtual void set_zoom(Game&, int32_t) = 0;
    virtual int32_t zoom_steps(Game&) = 0;
    virtual void limit_view(Map&) = 0;
    virtual void refresh_small_map(Game&) = 0;
    virtual void click_right(Game&, gui::Window&, int32_t id, int32_t note, uint32_t value) = 0;
    // Windows
    virtual bool position(gui::Window&, int32_t id, int32_t& x, int32_t& y) = 0;    // on a page of 800 x 600, also when the screen is wider
    virtual uint32_t open_statistics_page(Game&) = 0;                               // both: of the current view; return the number of the window
    virtual uint32_t open_options_page(Game&) = 0;
    virtual void mark_options_tab(gui::Window*) = 0;
    virtual void mark_statistics_tab(gui::Window*) = 0;
    virtual void show_police(gui::Window&) = 0;
    virtual void on_police_event(gui::Window&, int32_t id, int32_t note, uint32_t value) = 0;
    enum class Page { LoadGame, SaveGame, OptionsScreen, RentBuilding, TownScreen, Balance, Branches, Companies, Staff, Recipes, StatisticsScreen };
    virtual void at_end(gui::Window&, Page) = 0;                                    // what the page has to clean up
    // Saved games
    virtual bool load_game(const char* path) = 0;                                   // through everybody who watches it
    virtual bool save_game(Game&, const char* title, int32_t number) = 0;
    virtual const char*& load_error() = 0;
    virtual std::vector<std::string> saved_games(const char* pattern) = 0;          // names without directory, in the order of the system
    virtual bool read_head(const char* path, SaveHead&) = 0;                        // false: there is no such file
    virtual bool file_exists(const char* path) = 0;
    virtual bool remove_file(const char* path) = 0;
    virtual void format_date(const SaveHead::Time&, char (&date)[64], char (&time)[64]) = 0; // as the user's system writes them
    class Loading {                                                                 // of one file
    public:
        virtual bool good() = 0;
        virtual void skip(uint32_t bytes) = 0;
        virtual bool load(Game&, const char*& error) = 0;
    protected:
        ~Loading() = default;
    };
    virtual void show_loading(bool) = 0;                                            // the window that asks to wait, with the hourglass
    virtual Loading& open_save(const char* path) = 0;                               // one at a time
    virtual void close_save() = 0;
    virtual void lock(Game&) = 0;                                                   // nobody else changes the game
    virtual void unlock(Game&) = 0;
    virtual void clear(Game&) = 0;                                                  // after a file that could not be loaded
    // Graphics
    virtual void set_darkness(Game&, float) = 0;                                    // of the night, 0 to 0.5
    virtual float darkness() = 0;
    virtual SpriteLibrary& library() = 0;
    virtual Surface& display() = 0;
protected:
    ~TownViewPorts() = default;
};
void set_town_view_ports(TownViewPorts&);
TownViewPorts& town_view_ports();

enum AfterGame : int32_t { kLeaveTheProgram = 1, kNextCity = 2, kMainMenu = 4 };

// What the pages remember. The original keeps it in single variables, some of them in saved games.
struct SaveListState {
    Ptr<List>& games;                                       // of ListEntry; third: the path
    int32_t &chosen, &first;
    char (&to_delete)[260];
};
struct TownViewState {
    // Options
    Ptr<Sprite> &preview, &preview_daylight;                // three bytes for every pixel: colour and light
    int32_t& darkest;                                       // light in the preview
    SaveListState load, save;
    int32_t& last_save;                                     // number, -1: none
    char (&last_title)[64];
    int32_t &autosave_minutes, &autosaves, &scrolls_reversed;
    // Headquarters
    int32_t& extension_cost;
    struct { int32_t &place, &company, &number, &count; Ptr<Restaurant>& restaurant; char (&tasks)[512]; int32_t (&counts)[8]; } target; // of the syndicate; number from 1
    struct { uint8_t (&protects)[kCompanies]; int32_t& first; int32_t (&prices)[kCompanies]; } payers;
    int32_t& first_guarded;
    // Town
    struct { int32_t &tenth, &cost, &shown, &chosen; } site; // of a building that the user wants; kinds from 0
    struct { int32_t& price; Ptr<Building>& building; int32_t &warehouses, &position; Ptr<List>& all; Ptr<int32_t>& by_price; Ptr<City>& city; int32_t& size; } rent;
    struct { uint8_t& is_stopped; int32_t (&ingredients)[90]; int32_t (&slogans)[90]; Ptr<AdCampaign>& campaign; int32_t& ingredient; } advertising; // sorted by name
    int32_t &town_views, &statistics_views;                 // groups of buttons
    int32_t &zoom;
    // The game as a whole
    GameSettings& settings;
    int32_t& campaign_city;                                 // position
    List& campaign_cities;                                  // of names
    char (&city_name)[16];                                  // of the next game
    char (&file_to_load)[64];                               // by the next game; empty: none
    int32_t& after_game;                                    // an AfterGame
    int32_t& protection_money;                              // of the whole campaign
    // Statistics
    int32_t& first_year;
    struct { int32_t &year, &quarter, &first, &shown, &restaurant, &period; float& total; float (&profits)[20]; } balance; // quarter 0: the whole year; period -1: chosen freely
    struct { int32_t &restaurant, &graph, &first, &shown; float& total; float (&profits)[20]; Ptr<gui::Font>& font; } branches;
    struct { Ptr<Score> (&scores)[kCompanies]; Ptr<gui::Font>& font; uint8_t (&shown)[kCompanies]; int32_t& subject; } companies;
    struct { int32_t& first; Ptr<Company>& company; Ptr<gui::Font>& font; int32_t &employee, &marked_row, &restaurant; } staff;
    struct { int32_t &first; Ptr<gui::Font>& font; int32_t& order; Ptr<int32_t>& sorted; Ptr<List>& all; uint8_t (&groups)[12]; int32_t (&shown)[20]; int32_t& restaurant; } recipes;
    struct { int32_t& restaurant; Ptr<Company>& company; } statistics;
    // Glossary
    int32_t& building;
    struct Table { int32_t &step_x, &step_y, &first, &entry; } houses, persons;
    struct { int32_t &first, &entry; } icons;
    int32_t& person_variant;
};
void set_town_view_state(TownViewState&);
TownViewState& town_view_state();
} // namespace pc2::sim
