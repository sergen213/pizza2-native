// Map dragging. See docs/input-analysis.md.
#include <algorithm>
#include <cstring>
#include "game/internal.h"

namespace pc2::game {
using namespace guest;
namespace {
// Dragging the map with the right button. The original puts the pointer back to the middle of the view on every move and
// loses what the mouse moved in between (measured: about 40 %). The host locks the pointer during a drag, so
// its position simply runs on; every event is shown to the game as a step from the middle of the view.
constexpr int kMiddleX = 300, kMiddleY = 275, kReach = 250; // inside the map view at every width
struct Point { int x, y; };
constexpr Point unpack(uint32_t l) { return {int16_t(l), int16_t(l >> 16)}; }
constexpr uint32_t pack(int x, int y) { return uint32_t(uint16_t(x)) | uint32_t(uint16_t(y)) << 16; }
Point g_seen; // main guest thread
addr g_process_input;

// 1 = the map follows the mouse, 2 = it glides (Ctrl held at the start): the summed distance is then a speed.
bool dragging() {
    sim::Game* const game = game_or_none();
    return game && game->drag() != sim::Game::Drag::None;
}
// void MenuSystem::process_input(message, wparam, lparam), 0x525fd0
void process_input(Call& c) {
    using sim::gui::InputMessage;
    constexpr int32_t kLastOfButtons = 0x206;   // WM_RBUTTONDBLCLK
    const auto message = int32_t(c.args[0]);
    const bool mouse = message >= InputMessage::kMouseMove && message <= kLastOfButtons;
    const Point at = unpack(c.args[2]);
    uint32_t position = c.args[2];
    if (mouse && dragging()) {
        int x = 0, y = 0;
        if (message == InputMessage::kMouseMove) {
            // At most one step per event: its distance travels through a static variable. The rest follows with the next.
            x = std::clamp(at.x - g_seen.x, -kReach, kReach);
            y = std::clamp(at.y - g_seen.y, -kReach, kReach);
            g_seen.x += x; g_seen.y += y;
            auto& menu = ref<sim::gui::MenuSystem>(c.r.ecx);
            menu.mouse_x = kMiddleX;
            menu.mouse_y = kMiddleY;
        }
        position = pack(kMiddleX + x, kMiddleY + y);
    }
    c.r.eax = thiscall(g_process_input, c.r.ecx, {c.args[0], c.args[1], position});
    if (mouse && message == InputMessage::kRightDown) g_seen = at;
}

} // namespace

void install_input() { g_process_input = hook(function::kProcessInput, "process input", process_input, 12); }
} // namespace pc2::game
