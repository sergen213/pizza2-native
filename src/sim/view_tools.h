#pragma once
// Small things that the code of many pages needs.
#include <cstdint>
#include "sim/company.h"
#include "sim/game.h"
#include "sim/game_windows.h"
#include "sim/gui_window.h"
#include "sim/list.h"
#include "sim/missions.h"
#include "sim/player.h"
#include "sim/restaurant.h"

namespace pc2::sim {
inline Company& own_company(Game& g) { return *g.company(g.own_company()); }
inline Missions& missions(Game& g) { return *g.player(0)->missions(); }

// Text like that of printf, for elements of any kind.
[[gnu::format(printf, 3, 4)]] void print(gui::Window&, int32_t id, const char* format, ...);
// For numbers that are printed with two digits: the original's C library rounded halves up, ours takes the even digit.
double halves_up(double);

void repeat_button(gui::Window&, int32_t id);                // while it is held down
inline void show_all(gui::Window& w, int32_t first, int32_t count) { for (int32_t i = 0; i < count; ++i) w.show(first + i, true); }
inline void hide_all(gui::Window& w, int32_t first, int32_t count) { for (int32_t i = 0; i < count; ++i) w.hide_now(first + i); }

// The eight faces at the foot of a page, see show_mood().
template <class Rating> void show_moods(gui::Window& w, int32_t id, const char* title, Rating rating) {
    for (int32_t group = 0; group < kGuestGroups; ++group) show_mood(w, id, group, rating(group), title);
}
inline void show_no_moods(gui::Window& w, int32_t id) { show_moods(w, id, nullptr, [](int32_t) { return 0; }); }

// A slider beside a list of lines, of which only some are seen. It counts in hundredths of a line so that it moves smoothly.
constexpr int32_t kLine = 100;
void set_scroll_bar(gui::Window&, int32_t id, int32_t hidden_lines, int32_t first);

// The lines of choose_from_list(). The dialog deletes them.
List* new_choices();
void add_choice(List&, const char* text, uint32_t value = 0);

// A price that missions have changed for the next time: cheap is told how, and wins; otherwise it may be half as much again.
struct ChangedPrice {
    int32_t& cheap;
    int32_t& dear;
    int32_t percent_if_cheap;
    int32_t of(int32_t price) const { return cheap ? price * percent_if_cheap / 100 : dear ? price * 15 / 10 : price; }
    void use() const {
        if (cheap) --cheap;
        else if (dear) --dear;
    }
};
void show_too_expensive(Game&);
// The tutorial waits for something that the user does in a window.
bool tutorial_waits_at(Game&, int32_t step);
void finish_tutorial_step(Game&);
// The restaurant that the user has just chosen for all pages: the value of an Answer. Null: none, or not his.
inline Restaurant* chosen_restaurant(Game& g, uint32_t value) {
    return int32_t(value) == -1 ? nullptr : own_company(g).restaurants().at<Restaurant>(int32_t(value));
}
// The user goes on with something else.
inline void leave_dialog(Game& g) { if (g.dialog()) close_dialog(g); }
} // namespace pc2::sim
