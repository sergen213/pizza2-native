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
void destroy_game(Game&);                                       // everything in it; the memory stays
void add_city(Game&, City&, int32_t population, int32_t companies);     // with everything that a new city needs
void begin_new_game(Game&);                                     // as the settings say; after loading only the last steps
void run_game();                                                // returns to the main menu, or because the program ends
void step_game();                                               // moves the figures; called by a timer

// Events: game_events.cpp. These have the arguments of a window's handler.
void game_event(gui::Window*, int32_t id, gui::Note, uint32_t value);
void ignore_game_events(bool);                                  // all but the end of the program, while the objects of the game are incomplete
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
    virtual Object* create_clock() = 0;                         // with its thread
    virtual uint32_t drawing_function() = 0;                    // addresses for timers and windows
    virtual uint32_t step_function() = 0;
    virtual uint32_t small_map_handler() = 0;

    // A new game
    virtual void set_year(Object& clock, int32_t year) = 0;
    virtual int32_t campaign_year() = 0;
    virtual int32_t& campaign_money() = 0;                      // that is left from the last mission

    // Loading
    virtual uint32_t open_saved_game(const char* file) = 0;     // behind its header; 0: impossible
    virtual const char* load(Game&, uint32_t file) = 0;         // null: done, otherwise the part of the file that is damaged
    virtual void close_saved_game(uint32_t file) = 0;

    // The loop
    virtual void show_loading() = 0;                            // sim::show_loading(), which the wide screen replaces
    virtual bool wait_in_game() = 0;                            // not longer than a picture; true: the program ends
    virtual Point& drag_distance() = 0;                         // of the map, since it was drawn
    virtual bool is_key_down(int32_t key) = 0;                  // at this moment
    virtual void wake_up() = 0;                                 // the loop: something has changed
    virtual void change_scene(Game&) = 0;                       // change_to_next_view(), which the wide screen watches
    virtual int32_t& step_phase() = 0;                          // of Game::step()

    // Keys
    virtual bool ask_about_key(gui::Window&, int32_t key) = 0;  // whether the window's handler takes the key
    virtual bool end_film(gui::Window*, int32_t key) = 0;       // that fills the screen; false: there is none

    // Furniture and ingredients that hang on the mouse
    // The first two: can_stand() and Sprite::lies_on(), which the wide screen and the repairs of the game watch
    virtual bool can_place(Game&, int32_t x, int32_t y, bool commits, bool is_cell, int32_t view_x, int32_t view_y) = 0;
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
