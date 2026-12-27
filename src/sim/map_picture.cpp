#include "sim/map_picture.h"
#include <atomic>
#include <cstdlib>
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/game_queries.h"
#include "sim/game_start.h"
#include "sim/game_windows.h"
#include "sim/gui_canvas.h"
#include "sim/gui_menu.h"
#include "sim/gui_ports.h"
#include "sim/gui_window.h"
#include "sim/influence.h"
#include "sim/lock.h"
#include "sim/map.h"
#include "sim/map_ports.h"
#include "sim/map_view.h"
#include "sim/person.h"
#include "sim/placing.h"
#include "sim/program.h"
#include "sim/restaurant.h"
#include "sim/rounding.h"
#include "sim/screen.h"
#include "sim/sound.h"
#include "sim/sprite_library.h"
#include "sim/timers.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
constexpr int32_t kMapCanvas = 42, kBarBelowMap = 8014, kTextBelowMap = 8015;   // elements of the main window

// The right button is held. What the mouse has moved since the last picture is in GameStartPorts::drag_distance(): the windows' thread adds to it,
// the timer's thread takes it away.
struct MouseDrag {
    Point pressed;                                          // the pointer comes back to it
    uint32_t pressed_at;                                    // ms
    int32_t way;                                            // up, down and sideways added; almost none: it was a click
    uint32_t glided_at;                                     // ms
    float rest_x, rest_y;                                   // of the last picture, less than a dot
} g_drag;

void add(int32_t& to, int32_t v) { std::atomic_ref(to).fetch_add(v); }
int32_t take(int32_t& from) { return std::atomic_ref(from).exchange(0); }

// While a restaurant is built or torn down there is a picture instead of the room.
void draw_background(Game& g, gui::Window& w) {
    if (!w.find(kMapCanvas)) return;
    gui::Canvas& canvas = *w.canvas(kMapCanvas);
    canvas.redraw();
    window_ports().draw_building_site(*g.background(), canvas);
    game_start_ports().wake_up();
}
// The place in the middle of the view stays there.
void change_height(Game& g, Map& map) {
    const Size before = window_ports().map_view();
    const Point middle{map.view_x() + before.width / 2, map.view_y() + before.height / 2};
    window_ports().create_map_view(nullptr, g.view_height());
    window_ports().set_view_limits(map);
    const Size now = window_ports().map_view();
    move_view(g, map, middle.x - now.width / 2, middle.y - now.height / 2);
}
// The distance of the mouse is a speed here: so many dots a second.
void glide(Game& g, Map& map) {
    constexpr double kSecondsPerMs = 0.001f;                // the original's number is a float
    const uint32_t now = gui::ports().milliseconds(), passed = now - g_drag.glided_at;
    if (!passed) return;
    const double seconds = passed * kSecondsPerMs;
    const Point speed = game_start_ports().drag_distance();
    const auto x = float(speed.x * seconds + g_drag.rest_x);
    const double y = speed.y * seconds + g_drag.rest_y;     // only x is rounded before it is used
    const int32_t dx = truncate(x), dy = truncate(y), zoom = window_ports().zoom();
    g_drag.rest_x = float(double(x) - dx);
    g_drag.rest_y = float(y - dy);
    move_view(g, map, map.view_x() + (dx << zoom), map.view_y() + (dy << zoom));
    g_drag.glided_at = now;
}
void follow_mouse(Game& g, Map& map) {
    const int32_t zoom = window_ports().zoom(), sign = program().options.drags_backwards ? -1 : 1;
    Point& distance = game_start_ports().drag_distance();
    const int32_t dx = take(distance.x) << zoom, dy = take(distance.y) << zoom;
    move_view(g, map, map.view_x() + sign * dx, map.view_y() + sign * dy);
}
// Also when the person goes into a restaurant or comes out of it: then another view is wanted.
void follow_chosen_person(Game& g, const Map& map) {
    Person* const p = g.shown_person().get();
    if (!p || !g.person_was_chosen()) return;
    if (p->inside()) {
        Building& b = *p->pizzeria();
        Restaurant* const r = restaurant_of(g, b.company(), b.premises());
        if (r->map().get() != &map) {
            g.shown_restaurant() = r;
            window_ports().sound().choose_music();
            g.last_page_number(Game::RestaurantView) = g.page_number(Game::RestaurantView);
            g.page_number(Game::RestaurantView) = 1;
            if (g.next_view() != Game::RestaurantView) window_ports().menu().tell_game(gui::Note(GameNote::ShowRestaurant), 0);
        }
    } else if (g.played_city().map().get() != &map && g.next_view() != Game::CityView) window_ports().menu().tell_game(gui::Note(GameNote::ShowCity), 0);
    p->show_on_screen();
}
void draw_map(Game& g, Map& map) {
    const bool has_new_height = g.view_height() != window_ports().zoom();
    if (has_new_height) change_height(g, map);
    if (g.drag() == Game::Drag::Glide) glide(g, map);
    if (g.drag() == Game::Drag::Map) follow_mouse(g, map);
    follow_chosen_person(g, map);
    if (update_light(g, map)) map.changed() = 1;
    const Size view = window_ports().map_view();
    const Rect all{0, 0, view.width, view.height};
    window_ports().draw_map(map, all);
    if (has_new_height && g.view() >= Game::CityView && g.view() <= Game::OfficeView) {
        const Locked windows(*window_ports().menu().lock);  // the original goes without it, and the window can be closed at the same time
        if (gui::Window* const w = g.main_window().get()) for (const int32_t id : {kBarBelowMap, kTextBelowMap}) w->show(id, window_ports().zoom() == 2);
    }
    window_ports().menu().changed_part(all);
}
} // namespace

void draw_map_picture(Game& g) {
    {
        const Locked figures(g.figures_lock());
        if (!g.paused()) {
            List& maps = map_ports().library().maps();
            for (int32_t i = 0; i < maps.live; ++i) maps.at<Map>(i)->move_figures();
        }
        if (gui::Window* const w = window_ports().map_window().get(); w && g.background()) {
            const Locked windows(*window_ports().menu().lock);
            if (window_ports().menu().has(w)) {             // in the original a window that was closed just now crashes it
                draw_background(g, *w);
                map_is_drawn();
            }
            return;
        }
        if (Map* const map = g.shown_map().get()) {
            draw_map(g, *map);
            map_is_drawn();
        }
    }
    game_start_ports().wake_up();
}

void draw_ranges(Game& g, Map& map) {
    if (map.is_room()) return;
    for (int32_t c = 0; c < kCompanies; ++c) {
        Company* const company = g.company_or_none(c);
        if (!company || !company->shows_ranges()) continue;
        City* const city = g.city(g.current_city());
        if (!city) return;
        for (int32_t i = 0; i < city->buildings().count; ++i) {
            Building& b = *city->buildings().at<Building>(i);
            // The original compares the number of the company with that of the city. So one company switches the rings on for all of them.
            if ((b.type() != BuildingType::Poster && b.type() != BuildingType::Restaurant) || b.city() != c || !b.influence()) continue;
            if (const int32_t radius = b.influence()->radius(); radius > 0) map.draw_range(b.x(), b.y(), radius, g.company_or_none(b.company())->colour_index());
        }
    }
}

// The original put the pointer back to the middle of the view after every move, and lost what the mouse moved meanwhile. The host holds the
// pointer during a drag instead (src/game/input.cpp).
void drag_map(Game& g, int32_t element, gui::Note note, const MouseMove& mouse) {
    if (element != kMapCanvas) return;
    Point& distance = game_start_ports().drag_distance();
    switch (note) {
    case gui::Note::GraphicMove:
        if (g.drag() == Game::Drag::None || !g.shown_map()) return;
        add(distance.x, mouse.dx);
        add(distance.y, mouse.dy);
        g_drag.way += std::abs(mouse.dx) + std::abs(mouse.dy);
        g.timers().fire(g.drawing_timer());
        return;
    case gui::Note::GraphicRightPress: {
        constexpr int32_t kControl = 0x11;
        g.person_was_chosen() = 0;
        press_while_furnishing(g, int32_t(note));
        screen_host().show_pointer(ScreenHost::Pointer::None);
        const uint32_t now = gui::ports().milliseconds();
        g_drag = {.pressed = {mouse.x, mouse.y}, .pressed_at = now, .way = 0, .glided_at = now, .rest_x = 0, .rest_y = 0};
        distance = {0, 0};
        g.drag() = game_start_ports().is_key_down(kControl) ? Game::Drag::Glide : Game::Drag::Map;
        return;
    }
    case gui::Note::GraphicRightRelease: {
        constexpr int32_t kClickWay = 3;
        constexpr uint32_t kClickMs = 200;
        press_while_furnishing(g, int32_t(note));
        if (g.drag() != Game::Drag::None) {
            g.drag() = Game::Drag::None;
            window_ports().menu().set_mouse(g_drag.pressed.x, g_drag.pressed.y, false, false);
            screen_host().show_pointer(ScreenHost::Pointer::Arrow);
        }
        if (g_drag.way < kClickWay && gui::ports().milliseconds() - g_drag.pressed_at < kClickMs) choose_place(g);
        distance = {0, 0};
        return;
    }
    default: return;
    }
}
} // namespace pc2::sim
