// Pieces that the windows of the town, the options, the statistics and the glossary have in common.
#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include "sim/gui_ports.h"
#include "sim/messages.h"
#include "sim/new_list.h"
#include "sim/restaurant.h"
#include "sim/view_town_internal.h"

namespace pc2::sim {
namespace {
TownViewPorts* g_ports;
TownViewState* g_state;
}
void set_town_view_ports(TownViewPorts& p) { g_ports = &p; }
TownViewPorts& town_view_ports() { return *g_ports; }
void set_town_view_state(TownViewState& s) { g_state = &s; }
TownViewState& town_view_state() { return *g_state; }

// ---- texts and elements ----------------------------------------------------------------------------------------------------
void print(gui::Window& w, int32_t id, const char* format, ...) {
    char text[0x400];
    va_list arguments;
    va_start(arguments, format);
    std::vsnprintf(text, sizeof text, format, arguments);
    va_end(arguments);
    w.tell(id, gui::Kind{}, gui::Message::SetText, 0, gui::ports().share_text(text));
}
Hundredths::Hundredths(double value) {
    const long double hundredths = std::floor(std::fabs(static_cast<long double>(value)) * 100 + 0.5L);
    const auto whole = static_cast<long long>(hundredths);
    std::snprintf(text, sizeof text, "%s%lld.%02d", std::signbit(value) ? "-" : "", whole / 100, int(whole % 100));
}
void set_slider(gui::Window& w, int32_t id, int32_t last, int32_t value, bool reversed) {
    w.set_range(id, 0, last, reversed);
    w.set_value(id, value);
    w.follow_slider(id, true);
}
void play_film(gui::Window& w, int32_t id, const char* name) {
    int32_t x, y;
    place_of(w, id, x, y);
    char file[256];
    std::snprintf(file, sizeof file, "%s.bik", name);
    w.remove(id);
    w.add_film(id, x, y, file, false);
    w.tell(id, gui::Kind::Picture, gui::Message::StartFilm, 1);
}
ListEntry* new_entry(const char* text, uint32_t value, const char* second) {
    auto* const e = static_cast<ListEntry*>(host().allocate(sizeof(ListEntry)));
    e->create(text, value, 0);
    if (second) ListEntry::set(e->second, second);
    return e;
}
List* list_of_restaurants(Company& c) {
    List* const lines = new_list();
    const List& all = c.restaurants();
    for (int32_t i = 0; i < all.count; ++i) {
        Restaurant& r = *all.at<Restaurant>(i);
        lines->add(new_entry(r.name(), uint32_t(r.number())));
    }
    return lines;
}

// ---- screens ----------------------------------------------------------------------------------------------------------------
void ignore_decorations(gui::Window& w) {
    constexpr int32_t kFirst = 1041, kLast = 1045;          // little films
    for (int32_t id = kFirst; id <= kLast; ++id) w.set_feels_mouse(id, 0);
}
int32_t group_view_buttons(Game& g, gui::Window& w, int32_t own_button, bool also_missing) {
    const bool has_restaurant = town_view_ports().own_restaurants_in(g, g.current_city()) != 0;
    int32_t ids[5] = {own_button}, count = 1;
    for (int32_t id = kCityButton; id <= kOptionsButton; ++id)
        if (id != own_button && (id != kRestaurantButton || has_restaurant || also_missing)) ids[count++] = id;
    const int32_t group = w.add_group(gui::Group::Kind::OneDown, {ids, size_t(count)});
    if (!has_restaurant) {
        w.press(kRestaurantButton, false);
        w.show(kRestaurantButton, false);
    } else if (Company& c = own_company(g); !g.shown_restaurant() && c.restaurants().count) show_restaurant(g, *c.restaurants().at<Restaurant>(0));
    return group;
}
void show_money(Game& g, gui::Window& w, int32_t canvas) {
    g.money_display()->open(address_of(&w), canvas);
    g.money_display()->set(int64_t(own_company(g).money()), false);
}
void show_tutorial_if_running(Game& g) { if (!tasks(g).tutorial_is_off()) show_tutorial(g, true); }
void change_to(Game& g, int32_t view) {
    g.person_was_chosen() = 0;
    g.shown_person() = nullptr;
    change_view(g, view, 0);
}
void open_page_number(Game& g, int32_t view, int32_t page) {
    g.last_page_number(view) = g.page_number(view);
    g.page_number(view) = page;
}
bool on_screen_event(Game& g, gui::Window& w, int32_t id, gui::Note note, uint32_t, int32_t own_button) {
    constexpr int32_t kFirstLetter = 7000, kLastLetter = 7010;
    constexpr int32_t kViews[] = {1, 4, 5, 6, 7}, kProgram = 9;
    if (id >= kFirstLetter && id <= kLastLetter) {
        open_letter(g, int32_t(note), id);
        return true;
    }
    switch (note) {
    case gui::Note::Button:
        if (g.dialog()) close_dialog(g);
        if (id < kCityButton || id > kOptionsButton || id == own_button) return false;
        if (id == kRestaurantButton) show_own_restaurant(g);
        change_to(g, kViews[id - kCityButton]);
        return true;
    case gui::Note::WindowShow: g.messages().show(address_of(&w), kFirstLetter); return true;
    case gui::Note::WindowHide:
        g.messages().hide(false);
        close_tutorial(g);
        return true;
    case gui::Note::Answer:
        if (id == kRestaurantsChanged) w.show(kRestaurantButton, town_view_ports().restaurants_in(own_company(g), g.current_city()) != 0);
        else if (id == kLeaveProgram) change_view(g, kProgram, 0);
        else return false;
        return true;
    default: return false;
    }
}

// ---- graphs -----------------------------------------------------------------------------------------------------------------
void release(Ptr<gui::Font>& font) {
    if (!font) return;
    window_ports().menu().release_font(font.get());
    font = nullptr;
}
void load_graph_font(Ptr<gui::Font>& font) {
    if (font) window_ports().menu().release_font(font.get());
    font = window_ports().menu().load_font("VERDANA10.fnt");
}
void show_no_data(gui::Canvas& c, gui::Font& font) {
    constexpr int32_t kMiddle = 2;
    const Size s = c.size();
    gui::Drawing& d = gui::drawing();
    d.set_position(font, s.width / 2, s.height / 2 - font.ascent(), kMiddle);
    d.set_colour(font, 0);
    d.draw(font, *c.context, texts()[kNoData]);
    c.redraw();
}
} // namespace pc2::sim
