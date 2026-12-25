// Pieces that many windows have in common.
#include <algorithm>
#include <cstdio>
#include "sim/company.h"
#include "sim/game.h"
#include "sim/game_windows.h"
#include "sim/gui_window.h"
#include "sim/person.h"
#include "sim/restaurant.h"
#include "sim/texts.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace { WindowPorts* g_ports; }
void set_window_ports(WindowPorts& p) { g_ports = &p; }
WindowPorts& window_ports() { return *g_ports; }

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
    std::snprintf(file, sizeof file, "PLAYLOG_%d_0%d_02.spr", c->logo() + 1, window_ports().colour_number(*c) + 1);
    w.show(id, true);
    w.set_picture(id, file);
}
// 17 faces from angry to happy lie on each other, for every group of guests; the ids go back from those of the first group.
void show_mood(gui::Window& w, int32_t id, int32_t group, int32_t percent, const char* title) {
    constexpr int32_t kFaces = 17, kFirstName = 475;        // phrases
    char hint[256] = {};
    if (title) {
        if (group >= 0 && group < kGuestGroups) std::snprintf(hint, sizeof hint, texts()[1665], title, texts()[kFirstName + group], percent);
        else std::snprintf(hint, sizeof hint, texts()[1664], title, percent);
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
