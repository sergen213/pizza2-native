#include "sim/view_tools.h"
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include "sim/gui_press.h"
#include "sim/host.h"
#include "sim/new_list.h"
#include "sim/texts.h"
#include "sim/window_events.h"

namespace pc2::sim {
void print(gui::Window& w, int32_t id, const char* format, ...) {
    char text[1024];
    va_list arguments;
    va_start(arguments, format);
    std::vsnprintf(text, sizeof text, format, arguments);
    va_end(arguments);
    w.tell(id, gui::Kind{}, gui::Message::SetText, 0, gui::ports().share_text(text));
}
double halves_up(double v) {                                // only odd eighths lie in the middle between two hundredths
    const bool in_the_middle = std::fabs(std::fmod(v * 8, 2)) == 1;
    return in_the_middle ? std::nextafter(v, v * 2) : v;
}
void repeat_button(gui::Window& w, int32_t id) { w.tell(id, gui::Kind::Button, gui::Message::SetMode, int32_t(gui::PressMode::Repeat)); }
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
    return !t.tutorial_is_over() && t.tutorial_step() == step;
}
void finish_tutorial_step(Game& g) {
    ++g.player(0)->tasks()->tutorial_step();
    show_tutorial(g, false);
}
void show_too_expensive(Game& g) { show_message(g, kHelpWasRead, texts()[22], texts()[32], nullptr); }
} // namespace pc2::sim
