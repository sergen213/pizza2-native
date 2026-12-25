#pragma once
// Shared by the windows of the town, the headquarters, the options, the statistics and the glossary.
#include <array>
#include <cmath>
#include <initializer_list>
#include "sim/clock.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/game_windows.h"
#include "sim/gui_canvas.h"
#include "sim/gui_menu.h"
#include "sim/gui_window.h"
#include "sim/missions.h"
#include "sim/number_display.h"
#include "sim/player.h"
#include "sim/recipe.h"
#include "sim/rounding.h"
#include "sim/sound.h"
#include "sim/texts.h"
#include "sim/view_town_ports.h"
#include "sim/window_events.h"
#include "sim/window_ports.h"

namespace pc2::sim {
constexpr Colour kGood = 0x00a000, kBad = 0x0000ff, kPlain = 0;
constexpr Colour warning_if(bool warns) { return warns ? kBad : kPlain; }
constexpr int32_t kNoData = 296, kBlank = 16, kNothing = 61, kMinutes = 60, kNoMoney = 32, kAttention = 22; // phrases
constexpr int32_t kSliderStep = 100;                        // of a scroll bar, for one line

inline Company& own_company(Game& g) { return *g.company(g.own_company()); }
inline Missions& missions(Game& g) { return g.missions(); }
inline Goals& tasks(Game& g) { return *g.player(0)->tasks(); }
inline void tell_main_window(Game& g, int32_t what, uint32_t value = 0) { g.main_window()->notify(what, gui::Note::Answer, value); }
inline void help(Game& g, const char* file, int32_t title) { show_help(g, kHelpWasRead, file, texts()[title], nullptr); }
inline void refuse(Game& g, int32_t title, int32_t reason) { show_message(g, kHelpWasRead, texts()[title], texts()[reason], nullptr); }
inline void question(Game& g, int32_t yes, int32_t title, const char* text, gui::Window* owner = nullptr) { ask(g, yes, texts()[title], text, kNoAnswer, owner, -1, false); }
inline void show_restaurant(Game& g, Restaurant& r) {       // for all pages, not on the screen yet
    g.shown_restaurant() = &r;
    window_ports().sound().choose_music();
}

// Rewards and punishments of missions change prices. Both are counters.
struct PriceRule {
    int32_t &free, &dear;
    int32_t applied_to(int32_t price) const { return free ? 0 : dear ? price * 15 / 10 : price; }
    void use_up() const {
        if (free) --free;
        else if (dear) --dear;
    }
};

// Texts
[[gnu::format(printf, 3, 4)]] void print(gui::Window&, int32_t id, const char* format, ...);
inline void show_number(gui::Window& w, int32_t id, int32_t n) { print(w, id, "%d", n); }
inline void show_price(gui::Window& w, int32_t id, int32_t n) { print(w, id, "%d $", n); }
inline void show_percent(gui::Window& w, int32_t id, int32_t n) { print(w, id, "%d %%", n); }
inline void show_count(gui::Window& w, int32_t id, int32_t n, int32_t unit) { print(w, id, "%d %s", n, texts()[unit]); }
inline void show_phrase(gui::Window& w, int32_t id, int32_t number) { w.set_text(id, texts()[number]); }
struct Hundredths {                                         // of a number, as text. The original's C library rounds a half away from zero
    char text[48];
    explicit Hundredths(double);
};
inline void show_amount(gui::Window& w, int32_t id, double amount) { print(w, id, "%s $", Hundredths(amount).text); }

// Elements
inline void show_all(gui::Window& w, std::initializer_list<int32_t> ids, bool shown = true) { for (const int32_t id : ids) w.show(id, shown); }
inline void hide_all(gui::Window& w, std::initializer_list<int32_t> ids) { for (const int32_t id : ids) w.hide_now(id); }
inline void show_range(gui::Window& w, int32_t from, int32_t end) { for (; from < end; ++from) w.show(from, true); }
inline void hide_range(gui::Window& w, int32_t from, int32_t end) { for (; from < end; ++from) w.hide_now(from); }
inline void one_down(gui::Window& w, std::initializer_list<int32_t> ids) { w.add_group(gui::Group::Kind::OneDown, {ids.begin(), ids.size()}); }
inline gui::Canvas& canvas(gui::Window& w, int32_t id) { return *from_address<gui::Canvas>(w.tell(id, gui::Kind::Canvas, gui::Message::GetContent)); }
void set_slider(gui::Window&, int32_t id, int32_t last, int32_t value, bool reversed = false); // from 0; tells every step
inline void set_scroll_bar(gui::Window& w, int32_t id, int32_t hidden, int32_t first, bool reversed = false) { // for lines of which only a part is seen
    set_slider(w, id, hidden * kSliderStep, first * kSliderStep, reversed);
}
inline void place_of(gui::Window& w, int32_t id, int32_t& x, int32_t& y) { town_view_ports().position(w, id, x, y); } // where move() and add_...() would put it
inline void move(gui::Window& w, int32_t id, int32_t x, int32_t y) { gui::ports().move(w, id, x, y); }
void play_film(gui::Window&, int32_t id, const char* name);  // in the place of the present one

// Lists for choose_from_list(), which deletes them
ListEntry* new_entry(const char* text, uint32_t value, const char* second = nullptr);
List* list_of_restaurants(Company&);                        // value: their id

// The screens around the pages
enum ViewButton : int32_t { kCityButton = 1018, kRestaurantButton, kRecipesButton, kStatisticsButton, kOptionsButton };
void ignore_decorations(gui::Window&);
int32_t group_view_buttons(Game&, gui::Window&, int32_t own_button, bool also_missing = false); // returns the number of the group
void show_money(Game&, gui::Window&, int32_t canvas);
void show_tutorial_if_running(Game&);
void change_to(Game&, int32_t view);                        // and forget what was clicked
void open_page_number(Game&, int32_t view, int32_t page);   // the next time that the view opens a page
// What all screens do. False: it is something else.
bool on_screen_event(Game&, gui::Window&, int32_t id, gui::Note, uint32_t value, int32_t own_button);

// Graphs
void release(Ptr<gui::Font>&);
void load_graph_font(Ptr<gui::Font>&);
void show_no_data(gui::Canvas&, gui::Font&);
struct Quarters {                                           // of which a graph shows the last 40
    int32_t first, end;
    explicit Quarters(int32_t played) : first(played > 40 ? played - 40 : 0), end(played) {}
    int32_t count() const { return end - first; }
};
// A line with a shadow. y: where it begins. height(i) is what it shows at each step.
template <class Height> void draw_curve(gui::Canvas& c, int32_t bottom, float step, int32_t offset, float y, int32_t first, int32_t end, Colour colour, Height height) {
    float left = 0;
    for (int32_t i = first; i < end; ++i) {
        const float right = float(double(left) + step);
        const int32_t next = bottom - truncate(height(i));
        const int32_t x0 = truncate(left) + offset, y0 = truncate(y) + offset, x1 = truncate(right) + offset, y1 = next + offset;
        c.line(x0, y0 + 1, x1, y1 + 1, Colour(0));
        c.line(x0, y0, x1, y1, colour);
        left = right;
        y = float(next);
    }
}
} // namespace pc2::sim
