#pragma once
// The part of a map that the main window shows: the town, or the inside of a restaurant.
#include <cstdint>
#include "sim/person.h"

namespace pc2::sim {
struct Building;
struct Game;
struct Map;
struct Object;
struct Restaurant;
namespace gui { struct Window; }

void add_map_canvas(Game&, gui::Window&);                   // where the map is drawn, behind everything else in the window
void set_shown_map(Game&, Map*);
void show_map(Game&, Map&, bool is_room);
void show_town_map(Game&, Map&);
void show_inside(Game&, Restaurant&);
void set_background(Game&, const char* file);               // instead of a map; null: none
Object* load_background(const char* file);                  // a Picture; null: there is none. game_start.cpp
void move_view(Game&, Map&, int32_t x, int32_t y);          // as far as the map goes
void set_height(Game&, int32_t);                            // 0 near, 2 far
int32_t greatest_height(Game&);                             // that this computer can show
void set_daylight(Game&, float least);                      // 0: nights are dark, 1: always day
bool update_light(Game&, Map&);                             // for the time of the day; whether it changed
void draw_small_map(Game&);
void show_small_labels(Game&);
void count_guests_near(Game&, Building&, int32_t distance, int32_t (&counts)[kGuestGroups]);
// A canvas is empty until the timer's thread has drawn on it for the first time, which can take a second after loading. No picture is shown
// until then. The original shows a black town.
bool waits_for_map(Game&);
void map_is_drawn();                                        // told by draw_map_picture()
void save_from_time_to_time(Game&);                         // every minute of play
void stop_timers(Game&);
} // namespace pc2::sim
