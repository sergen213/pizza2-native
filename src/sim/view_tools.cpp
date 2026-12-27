// Small helpers that many pages share.
#include "sim/view_tools.h"
#include <cmath>
#include <cstdio>
#include "sim/gui_press.h"
#include "sim/host.h"
#include "sim/new_list.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"
#include "sim/window_events.h"

namespace pc2::sim {
double halves_up(double v) {                                // only odd eighths lie in the middle between two hundredths
    const bool in_the_middle = std::fabs(std::fmod(v * 8, 2)) == 1;
    return in_the_middle ? std::nextafter(v, v * 2) : v;
}
void set_scroll_bar(gui::Window& w, int32_t id, int32_t hidden_lines, int32_t first) {
    w.set_range(id, 0, hidden_lines * kLine, false);
    w.set_value(id, first * kLine);
    w.follow_slider(id, true);
}
List* new_choices() { return new_list(); }
void add_choice(List& to, const char* text, uint32_t value) {
    auto* const line = static_cast<ListEntry*>(host().allocate(sizeof(ListEntry)));
    line->create(text, value, 0);
    to.add(line);
}
bool tutorial_waits_at(Game& g, int32_t step) {
    Player::Tasks& t = *g.player(0)->tasks();
    return !t.is_over() && t.tutorial_step() == step;
}
void finish_tutorial_step(Game& g) {
    ++g.player(0)->tasks()->tutorial_step();
    show_tutorial(g, false);
}
void show_too_expensive(Game& g) { show_message(g, kHelpWasRead, texts()[text_id::kAttention], texts()[text_id::kNotEnoughMoney], nullptr); }
} // namespace pc2::sim
