#pragma once
// A game from its beginning to its end: how it is made, the loop that runs it, and what the window system tells the game itself.
#include <cstdint>
#include "sim/game.h"
#include "sim/gui_element.h"

namespace pc2::sim {
struct Employee;
struct Furniture;
struct Missions;
struct Picture;

constexpr uint32_t kGameBytes = 0x2e28;
constexpr int32_t kClockStep = 3125, kFastClockStep = 100;     // Clock::step_ms; the second one is a cheat
constexpr int32_t kMapElement = 99'999;                         // of the small map's window: the picture. All others are signs of buildings

// What the parts of the program tell the game through MenuSystem::tell_game(), besides the notes of the window system. The values are
// the authors' own numbers.
enum class GameNote : int32_t {
    TimeIsUp = -0x18684,                                        // the game is lost, or over
    Bankrupt = -0x18683,
    BuildingChosen = -0x1862c,                                  // from the list of the user's buildings
    MinutePassed = -0x18623,                                    // of real time
    HourPassed = -0x18622,                                      // of the game
    NameEntered = -0x1861a,                                     // of a person to look for; value: the text
    PersonChosen = -0x18619,                                    // from a list
    CompanyChosen = -0x18618,                                   // whom the user plays, for the authors
    GoOn = -0x1860a,                                            // after a pause
    QuarterPassed = -0x18609,
    ShowRestaurant = -0x18608,
    ShowCity = -0x18607,
};

// Creation and the loop: game_start.cpp, game_loop.cpp
void create_game(Game&);                                        // the new object becomes the running game on the way
void begin_new_game(Game&);                                     // as the settings say; after loading only the last steps
void run_game();                                                // returns to the main menu, or because the program ends
void step_game();                                               // moves the figures; called by a timer

// Events: game_events.cpp. These have the arguments of a window's handler.
void game_event(gui::Window*, int32_t id, gui::Note, uint32_t value);
void small_map_event(Game&, gui::Window&, int32_t id, gui::Note, uint32_t value);
void let_signs_feel(Game&, bool);                               // the mouse: those of the small map, but not while the user drags the view
void play_element_sound(gui::Window*, int32_t id, gui::Kind, uint32_t moment);

// What this part needs from others, besides ProgramState.
class GameStartPorts {
public:
    virtual Ptr<Game>& game_slot() = 0;                         // null: the main menu

    // Creation
    virtual uint32_t game_vtable() = 0;
    virtual void destroy(Object*) = 0;                          // through its virtual destructor; nullptr is allowed
    virtual void create_messages(Messages&) = 0;
    virtual void create_ingredients(Game&) = 0;
    virtual void create_furniture_types(Game&) = 0;
    virtual bool has_saved_games() = 0;
    virtual void set_brightness(Game&, float) = 0;
    virtual Object* create_clock() = 0;
    virtual Rivals* create_rivals() = 0;
    virtual uint32_t drawing_function() = 0;                    // addresses for timers and windows
    virtual uint32_t step_function() = 0;
    virtual uint32_t small_map_handler() = 0;

    // A new game
    virtual City* create_city(const char* name) = 0;
    virtual void add_city(Game&, City&, int32_t population, int32_t companies) = 0;
    virtual int32_t start_money(Game&) = 0;                     // by GameSettings::difficulty
    virtual Company* create_company(int32_t number) = 0;
    virtual Player* create_player() = 0;
    virtual void lead(Player&, int32_t company) = 0;
    virtual void create_missions(Player&) = 0;
    virtual void become_computer_player(Player&) = 0;
    virtual Employee* create_manager() = 0;                     // the player himself, in the pictures
    virtual void take_choice(Player&) = 0;                      // of the campaign
    virtual void set_year(Object& clock, int32_t year) = 0;
    virtual int32_t campaign_year() = 0;
    virtual int32_t& campaign_money() = 0;                      // that is left from the last mission
    virtual uint32_t company_colour(int32_t number) = 0;
    virtual void find_first_recipes(Company&) = 0;
    virtual void show_labels(Game&) = 0;                        // of the buildings, on the small map

    // Loading
    virtual uint32_t open_saved_game(const char* file) = 0;     // behind its header; 0: impossible
    virtual const char* load(Game&, uint32_t file) = 0;         // null: done, otherwise the part of the file that is damaged
    virtual void close_saved_game(uint32_t file) = 0;
    virtual void tell_damaged(const char* part) = 0;
    virtual void lock(Game&) = 0;                               // no other thread changes it
    virtual void unlock(Game&) = 0;

    // The loop
    virtual void show_loading() = 0;                            // sim::show_loading(), which the wide screen replaces
    virtual bool wait_in_game() = 0;                            // not longer than a picture; true: the program ends
    virtual Point& drag_distance() = 0;                         // of the map, since it was drawn
    virtual void wake_up() = 0;                                 // the loop: something has changed
    virtual void end_program() = 0;
    virtual void change_scene(Game&) = 0;                       // when another view is wanted
    virtual void stop_timers(Game&) = 0;
    virtual void close_page(Game&) = 0;
    virtual void close_tutorial(Game&) = 0;

    // Time and views
    virtual void pause(Game&) = 0;
    virtual void resume(Game&) = 0;
    virtual void move_figures(Game&) = 0;
    virtual void work_hour(Game&) = 0;
    virtual void save_now_and_then(Game&) = 0;
    virtual void change_view(Game&, int32_t view, int32_t option) = 0;
    virtual void open_building(Building&, int32_t option) = 0;
    virtual void move_view(Game&, Map&, int32_t x, int32_t y) = 0;

    // What keys and notes do
    enum class Text : int32_t { Space, Pause, TimeIsUp, AimMissed, Bankrupt };
    virtual const char* text(Text) = 0;
    virtual void tell_end(Game&, const char* title, const char* text) = 0;          // of the game
    virtual void show_pause(Game&, const char* title, const char* text) = 0;
    virtual void leave_game(int32_t why) = 0;
    static constexpr int32_t kAfterPause = 8;
    virtual void find_person(Game&, const char* name) = 0;
    virtual void show_chosen_person(Game&) = 0;
    virtual void play_other_company(Game&) = 0;
    virtual void list_buildings(Game&) = 0;                     // of the user
    virtual void ask_for_name(Game&) = 0;                       // of a person
    virtual void show_rivals(Game&) = 0;                        // for the authors
    virtual void quick_options() = 0;
    virtual void check_goals(Game&) = 0;
    virtual void offer_mission(Missions&) = 0;                  // by chance
    virtual int32_t announce_mission(Missions&) = 0;            // the tag of the message
    virtual void finish_mission(Missions&) = 0;
    virtual void stop_placing(Game&, bool tells_page) = 0;
    virtual void show_tutorial(Game&, bool) = 0;
    virtual bool ask_about_key(gui::Window&, int32_t key) = 0;  // whether the window's handler takes the key
    virtual bool end_film(gui::Window*, int32_t key) = 0;       // that fills the screen; false: there is none

    // Furniture and ingredients that hang on the mouse
    virtual bool can_place(Game&, int32_t x, int32_t y, bool commits, bool is_cell, int32_t view_x, int32_t view_y) = 0;
    virtual double furniture_price(Furniture&, Player& leader) = 0;
    virtual Player& leader_of(Company&) = 0;
    virtual void tell_figures(Game&, Restaurant&, Furniture&) = 0; // who is in the way of new furniture
    virtual bool lies_on_dough(Game&, Sprite&, Point) = 0;
    virtual int32_t extra_width() = 0;                          // of the pizza editor in the wide view
    // The mouse shows an ingredient (1), not the arrow; the ingredient may lie here; an ingredient is on its way.
    virtual uint8_t& shows_ingredient() = 0;
    virtual uint8_t& hides_ingredient() = 0;
    virtual uint8_t& ingredient_fits() = 0;
    virtual uint8_t& turns_ingredient() = 0;                    // 0: the next right click does not

    // For the authors. A secret word switches the cheats on.
    virtual int32_t& has_cheats() = 0;
    virtual int32_t& cheat_position() = 0;                      // in the secret word
    virtual bool file_exists(const char* name) = 0;
    virtual void save_picture(Picture&, const char* file) = 0;
    virtual void beep() = 0;
protected:
    ~GameStartPorts() = default;
};
void set_game_start_ports(GameStartPorts&);
GameStartPorts& game_start_ports();
} // namespace pc2::sim
