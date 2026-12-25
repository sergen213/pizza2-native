#pragma once
// The pages about saved games.
#include "sim/list.h"

namespace pc2::sim {
struct Game;
namespace gui { struct Window; }
void fill_load_game(gui::Window&);
void end_load_game();
void fill_save_game(gui::Window&);
void end_save_game();
void add_saved_games(List& to, const char* first_pattern, const char* second_pattern);  // either may be null
void list_saved_games(List& to, bool with_new);             // with_new: for saving, so without the automatic ones
void delete_list_of_games(Ptr<List>&);
bool has_saved_games();
int32_t first_free_save();                                  // number
bool load_saved_game(const char* path);                     // into the running game. Afterwards TownViewPorts::load_error() says why not
void save_again();
void ask_to_leave_program(Game&);                           // view_game_options.cpp; both on every page of the options
void leave_program(Game&);
} // namespace pc2::sim
