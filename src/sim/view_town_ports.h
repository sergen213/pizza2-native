#pragma once
// What the windows of the town, the headquarters, the options, the statistics and the glossary need from the program, and what their pages
// remember.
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
struct Font;
namespace gui { using sim::Font; struct Window; }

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


class TownViewPorts {
public:
    virtual bool position(gui::Window&, int32_t id, int32_t& x, int32_t& y) = 0;    // on a page of 800 x 600, also when the screen is wider
    enum class Page { LoadGame, SaveGame, OptionsScreen, RentBuilding, TownScreen, Balance, Branches, Companies, Staff, Recipes, StatisticsScreen };
    virtual void at_end(gui::Window&, Page) = 0;                                    // what the page has to clean up
    // Saved games
    virtual bool load_game(const char* path) = 0;                                   // through everybody who watches it
    virtual Ptr<const char>& load_error() = 0;
    virtual std::vector<std::string> saved_games(const char* pattern) = 0;          // names without directory, in the order of the system
    virtual bool read_head(const char* path, SaveHead&) = 0;                        // false: there is no such file
    virtual bool file_exists(const char* path) = 0;
    virtual bool remove_file(const char* path) = 0;
    virtual void format_date(const SaveHead::Time&, char (&date)[64], char (&time)[64]) = 0; // as the user's system writes them
    class Loading {                                                                 // of one file
    public:
        virtual bool good() = 0;
        virtual void skip(uint32_t bytes) = 0;
        virtual bool load(Game&, Ptr<const char>& error) = 0;
    protected:
        ~Loading() = default;
    };
    virtual void show_loading() = 0;                                                // sim::show_loading(), which the wide screen replaces
    virtual void show_hourglass(bool) = 0;                                          // or the arrow
    virtual Loading& open_save(const char* path) = 0;                               // one at a time
    virtual void close_save() = 0;
    // Graphics
    virtual float darkness() = 0;                                                   // of the night, 0 to 0.5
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
