// Moves the map with the edge of the screen, W A S D or a controller.
#include "game/game.h"
#include "game/internal.h"
#include "sim/map.h"
#include "win32/host.h"
#include <algorithm>
#include <chrono>
#include <cmath>

namespace pc2::game {
namespace {
using namespace guest;
std::atomic<float> g_x{0}, g_y{0};
std::atomic<uint32_t> g_keys{0};             // W A S D whose press reached the game rather than a text field
float g_speed = 900;                         // guest pixels per second at full strength
addr g_render, g_callback;

// 0x485140 draws one city or restaurant picture on the timer thread. Move the camera first, the way its own
// right-button scrolling does: 0x48b8a0(game, map, x, y) clamps to the map and marks everything dirty.
void render(Call& c) {
    static auto last = std::chrono::steady_clock::now();
    static double rest_x = 0, rest_y = 0;
    const auto now = std::chrono::steady_clock::now();
    const double dt = std::min(std::chrono::duration<double>(now - last).count(), 0.1);
    last = now;
    float x = g_x, y = g_y;
    constexpr uint32_t vks[4] = {'W', 'A', 'S', 'D'};
    uint32_t keys = g_keys;
    for (int i = 0; i < 4; ++i) if (!win32::key_down(vks[i])) keys &= ~(1u << i);
    g_keys = keys;
    x += float((keys >> 3 & 1)) - float(keys >> 1 & 1);
    y += float((keys >> 2 & 1)) - float(keys & 1);
    sim::Game& game = ref<sim::Game>(c.r.ecx);
    sim::Map* const map = game.shown_map().get();
    if ((x || y) && map && !game.background()) {
        const uint32_t zoom = ref<uint32_t>(kZoom) & 31;
        rest_x += std::clamp(x, -1.f, 1.f) * g_speed * dt;
        rest_y += std::clamp(y, -1.f, 1.f) * g_speed * dt;
        const int dx = int(rest_x), dy = int(rest_y);
        rest_x -= dx; rest_y -= dy;
        if (dx || dy) {
            const sim::Locked view(game.figures_lock());
            const uint32_t new_x = uint32_t(map->view_x()) + uint32_t(dx) * (1u << zoom), new_y = uint32_t(map->view_y()) + uint32_t(dy) * (1u << zoom);
            thiscall(function::kMoveMap, c.r.ecx, {to_guest(map), new_x, new_y});
        }
    } else rest_x = rest_y = 0;
    c.r.eax = thiscall(g_render, c.r.ecx, {c.args[0]});
}
void callback(Call& c) {
    constexpr uint32_t kToLowerCase = 'a' - 'A';
    if (sim::gui::Note(c.args[2]) == sim::gui::Note::Key)
        for (int i = 0; i < 4; ++i) if ((c.args[3] | kToLowerCase) == uint32_t("wasd"[i])) g_keys |= 1u << i;
    c.r.eax = call(g_callback, {c.args[0], c.args[1], c.args[2], c.args[3]});
}
} // namespace

bool playing_film() { return ref<volatile addr>(kFilmWindow) != 0 || !ref<volatile uint32_t>(kShownPage); }  // no page yet: the films at the start
void set_scroll(float x, float y) { g_x = x; g_y = y; }
void install_scroll(const Settings& s) {
    if (!s.edge_scroll && !s.controller) return;
    g_speed = 9.f * float(s.scroll_speed);
    g_render = hook(function::kDrawMap, "render", render, 4);
    if (s.edge_scroll) g_callback = hook(function::kGameEvent, "scroll keys", callback, 0);
}
} // namespace pc2::game
