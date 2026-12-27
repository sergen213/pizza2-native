#include "sim/map_view.h"
#include <algorithm>
#include <atomic>
#include "sim/building.h"
#include "sim/city.h"
#include "sim/clock.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/gui_canvas.h"
#include "sim/gui_menu.h"
#include "sim/gui_window.h"
#include "sim/influence.h"
#include "sim/lock.h"
#include "sim/map.h"
#include "sim/map_ports.h"
#include "sim/restaurant.h"
#include "sim/rounding.h"
#include "sim/sound.h"
#include "sim/sprite.h"
#include "sim/sprite_library.h"
#include "sim/timers.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
constexpr int32_t kMapCanvas = 42, kSmallMap = 99'999;      // ids of elements
constexpr int32_t kSmallMapSize = 128;
constexpr int32_t kDaylight = 251;
std::atomic<bool> g_canvas_is_empty = false;                // read without the lock of the figures

void remove_background(Game& g) {
    if (g.background()) window_ports().remove(g.background().get());
    g.background() = nullptr;
}
Point position_of(Person& p) {                              // where he stands
    if (!p.figure()) return {};
    const Point at = p.position();
    return {at.x + kFeet.x, at.y + kFeet.y};
}
} // namespace

void add_map_canvas(Game& g, gui::Window& w) {
    window_ports().map_window() = &w;
    const Size screen = window_ports().screen();
    gui::Canvas& canvas = *w.add_canvas(kMapCanvas, 0, 0, screen.width, screen.height);
    w.put_at(kMapCanvas, 0);
    window_ports().menu().put_to_back(w.number);
    w.set_feels_mouse(kMapCanvas, true);
    const Locked figures(g.figures_lock());                     // so that nobody draws the map at the same time, as he can in the original
    window_ports().create_map_view(&canvas, g.view_height());
    g_canvas_is_empty = true;
}
bool waits_for_map(Game& g) { return g_canvas_is_empty && (g.shown_map() || g.background()); }
void map_is_drawn() {
    if (!g_canvas_is_empty) return;
    const Locked windows(*window_ports().menu().lock);      // a picture that was begun before must not be shown any more
    g_canvas_is_empty = false;
}
void set_shown_map(Game& g, Map* map) {
    const Locked figures(g.figures_lock());
    g.shown_map() = map;
}
void set_background(Game& g, const char* file) {
    const Locked figures(g.figures_lock());
    remove_background(g);
    if (file) g.background() = load_background(file);
    if (gui::Element* const canvas = window_ports().map_window()->find_or_report(kMapCanvas)) canvas->redraw();
}
void show_map(Game& g, Map& map, bool is_room) {
    {
        const Locked figures(g.figures_lock());
        remove_background(g);
        if (!is_room) map_ports().library().drop_frames();  // pictures of people that do not fit any more
        else if (Restaurant& r = *g.shown_restaurant(); r.closed()) set_background(g, r.size() < 2 ? "BAUHINTERGRUND_MITTEL.tga" : "BAUHINTERGRUND_GROSS.tga");
        g.shows_room() = is_room;
        g.shown_map() = &map;
        window_ports().set_view_limits(map);
        // The original forgets this. When the user leaves the town before the next picture shows its new height, and comes back, it looks for cells
        // beside the map and crashes.
        if (!is_room) map.move_view(map.wanted_view_x(), map.wanted_view_y());
        map.changed() = 1;
    }
    draw_small_map(g);
}
void show_town_map(Game& g, Map& map) {
    window_ports().set_height(g.town_height());
    show_map(g, map, false);
}
void show_inside(Game& g, Restaurant& r) {
    if (r.building()) {
        r.building()->show();
        draw_small_map(g);
    }
    // The original lets a picture come between these two. It is one of the room from the height of the town, for which it looks beside the map and crashes.
    const Locked figures(g.figures_lock());
    show_map(g, *r.map(), true);
    window_ports().set_height(0);
}
void move_view(Game& g, Map& map, int32_t x, int32_t y) {
    const Size view = window_ports().map_view();
    const int32_t right = map.view_max_x() - map.view_margin_right() + view.width, bottom = map.view_max_y() + map.view_margin_bottom() + view.height;
    x = std::max(x, map.view_margin_left() + map.view_min_x());
    y = std::max(y, map.view_min_y() - map.view_margin_top());
    if (x + view.width >= right) x = right - view.width;
    if (y + view.height >= bottom) y = bottom - view.height;
    map.move_view(x, y);
    map.changed() = 1;
    if (&map == g.played_city().map().get()) draw_small_map(g);
}
void set_height(Game& g, int32_t height) {
    if (height >= 0 && height < 3) {
        g.view_height() = height;
        window_ports().sound().set_height(height);
    }
    if (!g.shows_room()) g.town_height() = g.view_height();
}
int32_t greatest_height(Game& g) { return g.memory_mb() < 65 || g.video_memory_mb() < 8 ? 1 : 2; }

void set_daylight(Game& g, float least) {
    constexpr int32_t kByHour[] = {70, 70, 73, 80, 95, 120, 200, 225, 240, 248, kDaylight, kDaylight, kDaylight, kDaylight, kDaylight, 248, 240, 225, 200, 120, 95, 80, 73, 70, 70};
    window_ports().least_daylight() = least;
    for (int32_t hour = 0; hour < 25; ++hour) g.light(hour) = truncate(double(kDaylight - kByHour[hour]) * least + kByHour[hour]);
    if (Map* const map = g.shown_map().get()) map->changed() = 1;
}
bool update_light(Game& g, Map& map) {
    constexpr int32_t kInside = 248, kMinutes = 60;
    const int32_t hour = g.clock().hour, minute = g.clock().shown_step * 5;
    const int32_t light = map.is_room() ? kInside : (g.light(hour) * (kMinutes - minute) + g.light(hour + 1) * minute) / kMinutes;
    int32_t& now = window_ports().light();
    if (now == light) return false;
    now = light;
    return true;
}

// The part that is seen and, for every building that advertises, how far that reaches, in the colour of its company.
void draw_small_map(Game& g) {
    Map* const map = g.played_city().map().get();
    const Locked windows(*window_ports().menu().lock);          // the thread that draws the map comes here, too. The original goes without it
    gui::Window* const w = window_ports().menu().find(g.small_map_number());
    if (!w || !map) return;
    gui::Canvas* const canvas = w->canvas(kSmallMap);
    if (!canvas) return;
    City& city = g.played_city();
    if (Object* const picture = g.small_map_is_plain() ? nullptr : city.small_picture().get()) static_cast<Sprite&>(*picture).draw(*canvas->context, 0, 0);
    else canvas->context->fill({0, 0, kSmallMapSize, kSmallMapSize}, 0);
    const Rect seen = map->visible_part();
    const int32_t width = seen.right - seen.left, height = seen.bottom - seen.top;
    const double across = double(kSmallMapSize) / width, down = double(kSmallMapSize) / height;
    for (int32_t i = 0, n = city.buildings().count; i < n; ++i) {
        Building* const b = city.buildings().at<Building>(i);
        if (!b || b->company() == -1 || !b->influence()) continue;
        const int32_t radius = b->influence()->radius();
        if (radius <= 0) continue;
        const int32_t x = truncate((b->x() - seen.left) * across), y = truncate((b->y() - seen.top) * down);
        if (Company* const c = g.company_or_none(b->company())) window_ports().draw_disc(*canvas, x, y, truncate(radius * down), c->colour());
    }
    const Size view = window_ports().map_view();
    const int32_t left = map->wanted_view_x() - seen.left, top = map->wanted_view_y() - seen.top;
    canvas->frame(left * kSmallMapSize / width, top * kSmallMapSize / height, (left + view.width) * kSmallMapSize / width, (top + view.height) * kSmallMapSize / height, gui::Colour(0xffffff));
    canvas->redraw();
}
void show_small_labels(Game& g) {
    gui::Window* const w = window_ports().menu().find(g.small_map_number());
    List& buildings = g.played_city().buildings();
    if (!w) return;
    for (int32_t i = w->count - 1; i >= 0; --i) w->remove(i);  // the ids of the labels are the numbers from 0
    for (int32_t i = 0, n = buildings.count; i < n; ++i) if (Building* const b = buildings.at<Building>(i)) b->show_on_small_map();
}

void count_guests_near(Game& g, Building& place, int32_t distance, int32_t (&counts)[kGuestGroups]) {
    std::ranges::fill(counts, 0);
    Map& map = *g.played_city().map();
    const Point middle = map.middle(*map.cell(place.place()));
    const Locked figures(g.figures_lock());                 // they come and go on another thread; the original does without it
    for (int32_t i = 0, n = g.people().count; i < n; ++i) {
        Person& p = *g.person(i);
        if (!p.is_guest() || p.inside() || p.is_dead()) continue;
        const Point at = position_of(p);
        const int32_t dx = middle.x - at.x, dy = middle.y - at.y;
        if (dx * dx + dy * dy * 4 < distance * distance * 4) ++counts[int32_t(p.role())];  // the map is seen from the side
    }
}

void save_from_time_to_time(Game& g) {
    constexpr int32_t kOptionView = 7;
    WindowPorts::AutomaticSaves& s = window_ports().automatic_saves();
    if (g.paused() || g.view() == kOptionView || s.minutes == -1 || ++s.passed < s.minutes) return;
    s.passed = 0;
    g.pause();
    const int32_t number = s.next >= s.count ? 0 : s.next;
    s.next = number + 1 >= s.count ? 0 : number + 1;
    g.save_to(nullptr, number);
    g.resume();
}
void stop_timers(Game& g) {
    for (int32_t* const id : {&g.steps_timer(), &g.drawing_timer()}) {
        if (*id != -1) g.timers().remove(*id);
        *id = -1;
    }
    g_canvas_is_empty = false;                              // nobody draws the map any more
}
} // namespace pc2::sim
