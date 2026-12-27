// Pieces that many windows have in common.
#include <algorithm>
#include <cstdio>
#include "sim/clock.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/game_windows.h"
#include "sim/gui_menu.h"
#include "sim/gui_window.h"
#include "sim/lock.h"
#include "sim/person.h"
#include "sim/restaurant.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace { WindowPorts* g_ports; }
void set_window_ports(WindowPorts& p) { g_ports = &p; }
WindowPorts& window_ports() { return *g_ports; }

void show_time(Game& g, gui::Window* w) {
    constexpr int32_t kTime = 1040, kQuarter = 8001;
    if (!w && !g.main_window()) return;
    char time[32], quarter[32];
    if (g.paused()) std::snprintf(time, sizeof time, "%s", texts()[text_id::kPause]);
    else std::snprintf(time, sizeof time, "%02d:%02d", g.clock().hour, g.clock().shown_step * 5);
    std::snprintf(quarter, sizeof quarter, "%d.%s %02d", g.clock().shown_quarter + 1, texts()[text_id::kQuarter], g.clock().year % 100);
    const Locked queue(*window_ports().menu().lock);
    // The thread of the clock comes here, too. The original takes the window before it has the lock; until then the page can be closed.
    if (!w && !(w = g.main_window().get())) return;
    if (w->find(kTime)) w->set_text(kTime, time);
    if (w->find(kQuarter)) w->set_text(kQuarter, quarter);
}
void show_stars(gui::Window& w) {
    constexpr int32_t kFirstStar = 8009, kStars = 5;
    const int32_t stars = game().shown_restaurant()->stars();
    for (int32_t i = 0; i < stars; ++i) w.show(kFirstStar + i, true);
    for (int32_t i = stars; i < kStars; ++i) w.hide_now(kFirstStar + i);
}
void show_logo(gui::Window& w, int32_t id, Company* c) {
    if (!c) {
        w.hide_now(id);
        return;
    }
    char file[64];
    std::snprintf(file, sizeof file, "PLAYLOG_%d_0%d_02.spr", c->logo() + 1, c->colour_index() + 1);
    w.show(id, true);
    w.set_picture(id, file);
}
// 17 faces from angry to happy lie on each other, for every group of guests; the ids go back from those of the first group.
void show_mood(gui::Window& w, int32_t id, int32_t group, int32_t percent, const char* title) {
    constexpr int32_t kFaces = 17, kFirstName = 475;        // phrases
    char hint[256] = {};
    if (title) {
        if (group >= 0 && group < kGuestGroups)
            std::snprintf(hint, sizeof hint, texts()[text_id::kHintWithNameAndPercent], title, texts()[kFirstName + group], percent);
        else std::snprintf(hint, sizeof hint, texts()[text_id::kHintWithPercent], title, percent);
    }
    constexpr int32_t kLast[kGuestGroups] = {0, -119, -102, -85, -68, -51, -34, -17};
    const int32_t first = id + kLast[std::max(group, 0)] - (kFaces - 1);
    for (int32_t i = 0; i < kFaces; ++i) w.hide_now(first + i);
    const int32_t face = first + (std::clamp(percent, 0, 100) * (kFaces - 1) + 50) / 100;
    w.show(face, true);
    if (*hint) w.set_hint(face, hint);
    else w.clear_hint(face);
}
} // namespace pc2::sim
