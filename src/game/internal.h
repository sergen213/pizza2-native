#pragma once
#include <cstdint>
#include "runtime/guest.h"
#include "sim/game.h"
#include "sim/gui_menu.h"

namespace pc2::game {
// Well-known objects of the verified build.
constexpr guest::addr kGame = 0x57c670;   // current game or 0
constexpr guest::addr kMenu = 0x57c5e0;   // menu system: input ring, windows
constexpr guest::addr kProgramEnds = 0x57c0d8, kWakesLoop = 0x57c5ac;    // events
constexpr guest::addr kNextPage = 0x56386c, kShownPage = 0x57c5b8, kFilmWindow = 0x57df90, kZoom = 0x580a50;
constexpr guest::addr kFileToLoad = 0x57bb54, kLoadError = 0x57cdac, kAutosaveMinutes = 0x57b9f0;
constexpr guest::addr kScreenWidth = 0x574734, kViewWidth = 0x571950, kBaseViewWidth = 0x571958, kCellsAround = 0x571960;
inline sim::Game* game_or_none() { return guest::ptr<sim::Game>(guest::ref<guest::addr>(kGame)); }
inline sim::gui::MenuSystem* menu_system() { return guest::ptr<sim::gui::MenuSystem>(guest::ref<guest::addr>(kMenu)); }

// Functions that are hooked here, or called so that the hooks of others see it.
namespace function {
enum : guest::addr {
    kRunGame = 0x404af0, kGameEvent = 0x4058d0, kShowLoading = 0x406910, kReadOptions = 0x406a90,
    kDrawGame = 0x485120, kDrawMap = 0x485140, kSetZoom = 0x485a80, kMaxZoom = 0x485ac0, kOpenView = 0x4859c0, kChangeScene = 0x485bb0,
    kSaveGame = 0x487520, kLoadGame = 0x4a0b80, kShowMessage = 0x482b70, kChangeView = 0x4850a0,
    kCanPlace = 0x489180, kMoveMap = 0x48b8a0, kDropInEditor = 0x499d20, kDropInNewRecipe = 0x49da50,
    kSetMapLimits = 0x4ed0a0, kCellAt = 0x4ed5a0, kUpperLeftCell = 0x4eda60, kUpperRightCell = 0x4edaf0,
    kCreateWindow = 0x523bb0, kCreatePictureWindow = 0x523c90, kSetBackground = 0x523900, kTakeScreen = 0x523de0,
    kProcessInput = 0x525fd0, kTellPlayer = 0x526870, kFindWindow = 0x528040,
    kAddElement = 0x530f80, kMoveElement = 0x531400, kPlaceOfElement = 0x5314a0, kAreaOfElement = 0x5314f0,
    kCreatePicture = 0x537230, kDrawPicture = 0x5374e0, kClearSurface = 0x539550, kFlip = 0x539860,
    kLoadSprite = 0x53cea0, kDrawSprite = 0x53d570, kDrawSpriteInView = 0x53d600, kFitsOnDough = 0x53d720, kAllocate = 0x54e221,
};
} // namespace function

// Runs on the game's main thread between two passes of its main loop: no menu callback active, no lock held.
void main_loop_pass();
void main_menu_pass();
// For the loops of the game. They wait for input, but not longer than a picture, and tell what the passes above need to know. true: the program
// ends.
bool wait_in_main_menu();
bool wait_in_game();
bool plays_opening();                      // the films at the start
// Instead of a room that is being built or torn down; the wide view has another place for it. Everything that draws it calls this.
void draw_building_site(guest::addr picture, guest::addr surface, int y);
int extra_pizza_width();                  // of the pizza editor in the wide view; widescreen.cpp
// The wide view draws some pictures in its own way. Everything that draws such a picture calls these; in the narrow view they only draw.
void draw_window_skin(guest::addr sprite, guest::addr surface, int x, int y);          // behind a window
void draw_window_picture(guest::addr picture, guest::addr surface, int x, int y);      // the same for a picture of the whole screen
void draw_element_picture(guest::addr sprite, guest::addr surface, int x, int y);      // of a button, a bar, ...
void draw_room_ground(guest::addr sprite, guest::addr surface, guest::addr changed_area, int x, int y, uint32_t light);
int decoration_chance();                  // of 10,000: that an animated decoration of a map starts when it is drawn
void install_input();                     // part of install_timing()

// ---- measurements and test switches ----
struct RedrawStats { uint64_t count, total_ns, max_ns; };
RedrawStats redraw_stats(bool reset);
constexpr int kUsualPeriodMs = 16;
void set_redraw_period(int ms);           // real milliseconds between city redraws while no window asks for them
int64_t game_time_ns();                   // the clock that set_speed() scales
void let_time_jump(bool);                 // over all waiting: days in seconds, with the same work of all threads as in the real game
bool time_jumps();
void stop_game_time(int64_t ns);          // it stands still at this time; only in a copy of the process, where no other thread runs
bool wait_game_time(uint32_t handle, uint32_t ms); // waits on that clock; true: the object was signalled or the program ends
void wait_for_input(uint32_t ms);         // real time, or until there is some
void input_arrived();                     // after a message for the game's window, on its thread
} // namespace pc2::game
