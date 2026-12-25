#pragma once
#include <cstdint>
// Puts the native game code (src/sim) in the place of the original's functions while the rest of the original program still
// runs. Everything here goes away when no original code is left; progress is in docs/port-status.md.

namespace pc2::port {
void install_host();    // always, after the program is mapped: native code needs it even where nothing is replaced
void install();         // every part below, before the program starts

void connect_texts();       // called by install_host()
void install_texts();
void connect_preferences(); // called by install_host()
void install_preferences();
void install_city_screen();
void install_random();
void install_clock();
void create_clock(uint32_t memory, uint32_t stream);    // with its thread; both are addresses, stream 0: a new game
void set_year(uint32_t clock, uint32_t year);
void connect_restaurant();  // called by install_host()
void install_restaurant();
void install_windows();
void install_map();
void install_drawing();
void install_recipes();
void connect_views();       // called by install_host()
void install_views();
void connect_branch_views();    // called by install_host()
void install_branch_views();
void connect_town_views();  // called by install_host()
void install_town_views();
void connect_object_views();
void install_object_views();
void connect_menu_views();  // called by install_host()
void install_menu_views();
void install_company();
void install_company_ports();   // always, as install_host()
void connect_toolkit();     // called by install_host()
void install_toolkit();
void install_screen();
void install_start();
void connect_sound();       // called by install_host()
void install_sound();
void install_films();
void connect_screen_parts(); // called by install_host()
void install_screen_parts();
void connect_city();        // called by install_host()
void install_city();
void connect_people();      // called by install_host()
void install_people();
void connect_players();     // called by install_host()
void install_players();
void connect_goals();       // called by install_host()
void install_goals();
void install_rivals();
void connect_missions();    // called by install_host()
void install_missions();
} // namespace pc2::port
