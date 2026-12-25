#pragma once
// The windows around the games: the main menu and its pages, the results after a game, saved games. And what they and some dialogs keep
// while they are open.
#include <cstddef>
#include <cstdint>
#include <functional>
#include "sim/list.h"
#include "sim/program.h"
#include "sim/score.h"
#include "sim/window_events.h"

namespace pc2::sim {
struct Company;
struct Game;
struct NameTable;
struct Recipe;

// Why the main loop leaves the game or shows its results. The values are the authors' numbers.
enum class GameEnd : int32_t { None = 0, Quit = 1, MissionWon = 2, FreeGameWon = 4, FreeGameLost = 5, GivenUp = 6, MissionLost = 7, Pause = 8 };
// Views without a map: numbers for change_view(). They are also pages of the main menu, which has the same windows.
namespace result_view {
constexpr int32_t kLost = 9, kPoints = 10, kCurves = 11, kNotFulfilled = 12, kCampaigns = int32_t(MenuPage::Campaigns), kLoadGame = int32_t(MenuPage::LoadGame),
                  kPlaySavedGame = int32_t(MenuPage::PlaySavedGame);
}

// The person that the user makes on the page of his character.
struct Character {
    int32_t colour;
    int32_t talents[6];
    char player_name[64];
    int32_t hair, head, difficulty, look, logo, points_left, mouth;
    char company_name[64];
    int32_t eyes;
};
// The page of a free game, and the list that opens from it.
struct FreeGameState {
    Ptr<gui::Window> list;
    int32_t unknown_04;
    List cities;                                            // of CityFile
    int32_t marked, first;                                  // lines
    int32_t reply;                                          // Answer that the page gets
    Ptr<gui::Window> page;
    int32_t chosen;                                         // value of the line
    Ptr<List> lines;                                        // of ListEntry
    uint8_t list_is_open, unused[3];
};
struct MenuState {
    int32_t shown_player;                                   // in the window about the computer players
    char typed[64];                                         // the answer to ask_for_text()
    Character character;
    Ptr<Score> curve_totals[6], point_totals[6];            // of all companies, while these windows are open
    FreeGameState free_game;
    int32_t notice_is_read;                                 // see show_notice()
    int32_t first_game;                                     // line of the list of saved games
    int32_t question_reply;                                 // note that question_owner gets
    char game_to_delete[260];
    Ptr<gui::Window> question_owner;                        // in the main menu
    Ptr<List> games, games_in_view;                         // saved ones, in the main menu and after a lost mission
    int32_t first_game_in_view;
};
static_assert(offsetof(MenuState, character) == 0x44 && offsetof(MenuState, curve_totals) == 0x100 && offsetof(MenuState, free_game) == 0x130);
static_assert(offsetof(MenuState, notice_is_read) == 0x170 && offsetof(MenuState, games) == 0x284 && sizeof(MenuState) == 0x290);

// The best three of a city.
struct Records {
    struct { char name[64]; int32_t points; } places[3];
};
static_assert(sizeof(Records) == 0xcc);

// What these windows need from the program, and from functions that are not native yet.
class MenuPorts {
public:
    virtual MenuState& state() = 0;
    virtual GameSettings& settings() = 0;
    virtual UserOptions& options() = 0;
    virtual MenuPage page() = 0;
    virtual MenuPage& next_page() = 0;
    virtual GameEnd& game_end() = 0;
    virtual int32_t& film_plays() = 0;
    virtual List& campaign_cities() = 0;                    // short names, in the order of the missions
    virtual int32_t& result_subject() = 0;                  // of both windows with results: 0 to 7, or -1 for all together
    virtual bool& curve_is_shown(int32_t company) = 0;
    virtual int32_t spare_logo() = 0;                       // for a rival who has the user's
    virtual int32_t spare_colour() = 0;
    virtual void write_options() = 0;
    virtual void end_program() = 0;
    virtual void close_upper_page() = 0;
    virtual void show_notice(const char* button, const char* text) = 0;     // until the user has read it
    virtual void play_film(gui::Window* behind, const char* file) = 0;
    virtual void set_map_detail(int32_t) = 0;

    virtual bool read_record(const char* name, Records&) = 0;
    virtual void write_record(const char* name, const Records&) = 0;
    virtual void each_loose_city(const std::function<void(const char* file)>&) = 0;   // that is not in an archive
    virtual void list_saved_games(List&) = 0;               // the newest one last
    virtual bool delete_file(const char* name) = 0;
    virtual uint32_t end_of_saved_games(bool in_view) = 0;  // addresses for windows: forget_saved_games(), ...
    virtual uint32_t question_handler() = 0;                // ... on_menu_question_event()

    virtual void show_portrait(gui::Window&, int32_t id, int32_t look, const int32_t (&parts)[4]) = 0;  // by Portraits::Part
    virtual int32_t portrait_count(int32_t part) = 0;
    virtual NameTable& names() = 0;
    virtual NameTable* load_names(const char* file) = 0;    // null: there are none

    // The game
    virtual int32_t& marked_line() = 0;                     // of a dialog's list, by keys; -1: none
    virtual void keep_chosen_line(Game&) = 0;               // of the dialog's list: its value, when the list is gone
    virtual uint32_t open_headquarters_page(Game&) = 0;
    virtual uint32_t open_administration_page(Game&) = 0;
    virtual void resume(Game&) = 0;                         // after a pause
    virtual void play_company(Game&, int32_t player) = 0;   // the user changes to another company
    virtual void total_scores(Game&, Ptr<Score> (&)[6]) = 0; // makes them
    virtual void enter_record(Game&) = 0;                   // of the city, if the user is good enough
    virtual void keep_player(Game&) = 0;                    // and his company, for the next attempt at the mission
    virtual void forget_mission(Game&) = 0;                 // the offered one
    virtual void pay_other(Company&, float) = 0;
    virtual void earn_other(Company&, float) = 0;
    virtual bool owns_recipe(Company&, Recipe*) = 0;
    virtual uint8_t& holds_ingredient() = 0;                // the mouse, on the pages of the recipes
protected:
    ~MenuPorts() = default;
};
void set_menu_ports(MenuPorts&);
MenuPorts& menu_ports();

// Text of an element, like printf. Any kind of element that has one.
[[gnu::format(printf, 3, 4)]] void print(gui::Window&, int32_t id, const char* format, ...);
struct HelpText { int32_t id, phrase; };
constexpr int32_t kHelpLine = 1065;                         // where a window shows them
constexpr gui::Colour kZero = 0, kNegative = 0xff, kPositive = 0xa000;  // of numbers: black, red, green
void make_repeating(gui::Window&, int32_t button);        // while it is held
void show_company_logo(gui::Window&, int32_t id, int32_t logo, int32_t colour);
void show_help_line(gui::Window&, gui::Note, uint32_t value);   // Note::Hover and Note::HoverLeave

// view_menu.cpp
void fill_briefing(gui::Window&);
void fill_start_options(gui::Window&);
void fill_character(gui::Window&);
void on_main_menu_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_briefing_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_start_options_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_character_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
// view_free_game.cpp
void fill_free_game(gui::Window&);
bool read_records(const char* name, Records&);
void on_free_game_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_free_game_list_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
// view_saved_games.cpp
void fill_start_load_game(gui::Window&);
void fill_load_game_screen(gui::Window&);
void forget_saved_games();
void forget_saved_games_in_view();
void on_menu_question_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_start_load_game_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_load_game_screen_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
// view_results.cpp
void fill_result_curves(gui::Window&);
void fill_result_points(gui::Window&);
void on_result_curves_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_result_points_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
// view_game_dialogs.cpp
void show_chosen_player(gui::Window&);
void fill_player_status(gui::Window&);
void on_player_status_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_not_fulfilled_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_pause_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_question_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_text_request_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_line_list_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_town_list_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_tutorial_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_offer_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_notice_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_mission_failed_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
// view_tabs.cpp: which tabs a view has at the moment, and which one is pressed
void mark_town_tabs(gui::Window&);
void mark_headquarters_tabs(gui::Window&);
void mark_administration_tabs(gui::Window&);
void mark_restaurant_tabs(gui::Window&);
void mark_rival_tabs(gui::Window&);
void mark_recipe_tabs(gui::Window&);
void mark_statistics_tabs(gui::Window&);
void mark_option_tabs(gui::Window&);
void on_town_tabs_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_headquarters_tabs_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_administration_tabs_event(gui::Window&, int32_t id, gui::Note, uint32_t value);
void on_restaurant_tabs_event(gui::Window&, int32_t id, gui::Note, uint32_t value);

void set_help_texts(gui::Window&, const HelpText*, size_t count);
template <size_t N> void set_help_texts(gui::Window& w, const HelpText (&t)[N]) { set_help_texts(w, t, N); }
} // namespace pc2::sim
