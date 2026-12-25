#pragma once
// The program around the games: how it starts, its options, the main menu and its end. A game itself: game_start.h.
#include <cstdint>
#include "sim/object.h"
#include "sim/settings.h"

namespace pc2::sim {
struct Archives;
struct List;
struct NameTable;
struct Portraits;
struct Sound;
struct SoundOptions;
struct SpriteLibrary;
struct Surface;
namespace gui {
struct MenuSystem;
struct Window;
}

// Which page of the main menu comes next. Everybody may set it; the values are the authors' numbers.
enum class MenuPage : int32_t {
    Same = 0,
    Main = 21,
    Campaigns = 22,
    Play = 23,                                          // the game that GameSettings describes
    FreeGame = 24,
    LoadGame = 25,                                      // these two lie over another page
    Nothing = 26,
    Options = 27,
    Character = 28,                                     // of the player in a campaign
    PlaySavedGame = 29,
};

// What the parts of the program share. It exists once.
struct ProgramState {
    uint32_t& window_thread;                            // it opens the game's window and takes the messages for it
    uint32_t& window;
    int32_t& window_is_ready;                           // and everything that belongs to it
    int32_t& window_ends;                               // the thread has to stop
    Ptr<gui::MenuSystem>& menu;
    Ptr<Surface>& display;
    Ptr<Archives>& files;                               // of windows, sounds, films, texts
    Ptr<Archives>& map_files;                           // of the maps
    Ptr<SpriteLibrary>& library;
    Ptr<NameTable>& names;
    Ptr<Portraits>& portraits;
    Ptr<Sound>& sound;
    List& campaign_cities;                              // short names in the order of the missions
    MenuPage& page;                                     // of the main menu
    MenuPage& next_page;
    Ptr<gui::Window>& upper_page;                       // LoadGame or Options
    Ptr<gui::Window>& loading_window;                   // "please wait"
    int32_t& notice_is_read;                            // in such a window
    int32_t& is_busy;                                   // a film, or loading: music does not change
    int32_t& game_is_left;                              // by the user; reasons: GameStartPorts::leave_game()
    UserOptions& options;
    SoundOptions& sound_options;
    GameSettings& settings;                             // of the next game
    int32_t (&logos)[8];                                // mixed. The user gets the first ones that nobody else has...
    int32_t (&colours)[8];
};

class ProgramPorts {
public:
    virtual ProgramState& state() = 0;
    virtual void begin() = 0;                           // of the program: what the system has to give for all the rest
    virtual void end() = 0;
    virtual const char* directory() = 0;                // of the game, with a \ at the end
    virtual void create_folders() = 0;                  // for saved games, menus and pizzas
    virtual void load_texts() = 0;
    virtual const char* language() = 0;                 // of the texts, as it is part of names of files
    virtual const char* keep(const char* text) = 0;     // a copy that original code can read and that stays

    // The options of the last time. The size of what there was, not more than bytes; 0: nothing
    virtual uint32_t read_setting(const char* name, void* to, uint32_t bytes) = 0;
    virtual void write_setting(const char* name, const void* from, uint32_t bytes) = 0;

    // The game's window. Its messages go to MenuSystem::receive().
    virtual void start_window_thread() = 0;             // which calls run_window()
    virtual uint32_t open_window() = 0;                 // 0: impossible
    virtual bool handle_message() = 0;                  // or waits for one, but not long; false: the program ends
    virtual void close_window() = 0;
    virtual void wait_for_window() = 0;                 // a moment

    virtual bool program_ends() = 0;
    virtual bool wait_in_main_menu() = 0;               // not longer than a picture; true: the program ends
    virtual bool plays_opening() = 0;
    virtual void play_film(const char* file) = 0;       // the whole screen

    virtual Portraits* create_portraits(Surface&, Archives&) = 0;
    virtual int32_t portrait_count(int32_t part) = 0;
    virtual NameTable* load_names(Archives&, const char* file) = 0;
    virtual SpriteLibrary* create_library(Archives&) = 0;
    virtual void destroy(Object*) = 0;                  // through its virtual destructor; nullptr is allowed
    virtual const char* company_name(int32_t number) = 0;
    static constexpr int32_t kCompanyNames = 42;
    virtual uint32_t game_event() = 0;                  // addresses of sim::game_event() and play_element_sound()
    virtual uint32_t element_sound() = 0;

    // Windows of the main menu, hidden and filled with what belongs in them
    virtual gui::Window* open_page(MenuPage) = 0;
    virtual gui::Window* open_loading_window() = 0;
    virtual gui::Window* open_notice() = 0;
    // These three are functions of this file that others watch or replace.
    virtual void read_options() = 0;
    virtual void show_loading(bool grey) = 0;           // the wide screen
    virtual void run_game() = 0;                        // checks of saved games
protected:
    ~ProgramPorts() = default;
};
void set_program_ports(ProgramPorts&);
ProgramState& program();

void run_program();                                     // from the start to the end
void run_window();                                      // the thread of the game's window
void open_archives();
void create_menu();                                     // the window system, in the way the game wants it
void run_main_menu();                                   // until the program ends
void close_upper_page();
void end_drawing();                                     // and sound

void choose_defaults(GameSettings&);                    // of a new game, much of it by chance
void read_options();
void write_options();

void show_loading(bool grey);                           // grey: over the picture on the screen, without its colours
void end_loading();
void begin_loading_progress(int32_t last);               // what counts as complete
void show_loading_progress(int32_t now);
void show_notice(const char* button, const char* text); // until the user has pressed the button
} // namespace pc2::sim
