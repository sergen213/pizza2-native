// Lost clicks and map dragging. See docs/input-analysis.md.
#include <algorithm>
#include <cstring>
#include "game/internal.h"

namespace pc2::game {
using namespace guest;
namespace {
template <size_t N> void patch_bytes(addr at, const uint8_t (&from)[N], const uint8_t (&to)[N]) { patch(at, from, to); }

// Dragging the map with the right button. The original puts the pointer back to the middle of the view on every move and
// loses what the mouse moved in between (measured: about 40 %). The host locks the pointer during a drag, so
// its position simply runs on; every event is shown to the game as a step from the middle of the view.
constexpr int kMiddleX = 300, kMiddleY = 275, kReach = 250; // inside the map view at every width
struct Point { int x, y; };
constexpr Point unpack(uint32_t l) { return {int16_t(l), int16_t(l >> 16)}; }
constexpr uint32_t pack(int x, int y) { return uint32_t(uint16_t(x)) | uint32_t(uint16_t(y)) << 16; }
Point g_seen; // main guest thread
addr g_set_pointer, g_process_input;

// 1 = the map follows the mouse, 2 = it glides (Ctrl held at the start): the summed distance is then a speed.
bool dragging() {
    const addr game = ref<addr>(kGame);
    return game && ref<uint32_t>(game + 0x2d98);
}
// void MenuSystem::set_pointer(x, y, purge, notify), 0x527e20
void set_pointer(Call& c) {
    switch (c.r.eip) {
    case 0x489745: case 0x48961b: return; // each move of a drag, and its start
    default: c.r.eax = thiscall(g_set_pointer, c.r.ecx, {c.args[0], c.args[1], c.args[2], c.args[3]});
    }
}
// void MenuSystem::process_input(message, wparam, lparam), 0x525fd0
void process_input(Call& c) {
    const uint32_t message = c.args[0];
    const bool mouse = message >= 0x200 && message <= 0x206;
    const Point at = unpack(c.args[2]);
    uint32_t position = c.args[2];
    if (mouse && dragging()) {
        int x = 0, y = 0;
        if (message == 0x200) {
            // At most one step per event: its distance travels through a static variable. The rest follows with the next.
            x = std::clamp(at.x - g_seen.x, -kReach, kReach);
            y = std::clamp(at.y - g_seen.y, -kReach, kReach);
            g_seen.x += x; g_seen.y += y;
            ref<int32_t>(c.r.ecx + 0x248) = kMiddleX;
            ref<int32_t>(c.r.ecx + 0x24c) = kMiddleY;
        }
        position = pack(kMiddleX + x, kMiddleY + y);
    }
    c.r.eax = thiscall(g_process_input, c.r.ecx, {message, c.args[1], position});
    if (mouse && message == 0x204) g_seen = at;
}

// The main thread adds to the pending distance while the timer thread reads and clears it. Make both steps atomic.
void install_atomic_distance() {
    constexpr uint8_t add[34] = {0x8b, 0x51, 0x08, 0x8b, 0x3d, 0x60, 0xc6, 0x57, 0x00, 0x03, 0xfa, 0x8b, 0x15, 0x64, 0xc6, 0x57, 0x00, 0x89, 0x3d, 0x60, 0xc6, 0x57, 0x00, 0x8b, 0x41, 0x0c, 0x03, 0xd0, 0x89, 0x15, 0x64, 0xc6, 0x57, 0x00};
    constexpr uint8_t locked[34] = {0x8b, 0x51, 0x08, 0xf0, 0x01, 0x15, 0x60, 0xc6, 0x57, 0x00, 0x8b, 0x51, 0x0c, 0xf0, 0x01, 0x15, 0x64, 0xc6, 0x57, 0x00, // edx and edi are reloaded after this
                                    0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90};
    struct Take { addr at; uint8_t length, from[6], clear[2], swap[2]; uint32_t variable; };
    constexpr Take takes[] = {
        {0x4853c3, 6, {0x8b, 0x15, 0x60, 0xc6, 0x57, 0x00}, {0x31, 0xd2}, {0x87, 0x15}, 0x57c660}, // inverted: edx, ebp
        {0x4853c9, 6, {0x8b, 0x2d, 0x64, 0xc6, 0x57, 0x00}, {0x31, 0xed}, {0x87, 0x2d}, 0x57c664},
        {0x4853df, 5, {0xa1, 0x60, 0xc6, 0x57, 0x00}, {0x31, 0xc0}, {0x87, 0x05}, 0x57c660},       // normal: eax, edx
        {0x4853eb, 6, {0x8b, 0x15, 0x64, 0xc6, 0x57, 0x00}, {0x31, 0xd2}, {0x87, 0x15}, 0x57c664},
    };
    const addr code = alloc_pages(4096, true);
    if (!code) return;
    patch_bytes(0x4896a3, add, locked);
    addr stub = code;
    for (const auto& t : takes) { // xor reg, reg; xchg reg, [variable]; ret
        uint8_t* p = ptr<uint8_t>(stub);
        std::memcpy(p, t.clear, 2);
        std::memcpy(p + 2, t.swap, 2);
        std::memcpy(p + 4, &t.variable, 4);
        p[8] = 0xc3;
        uint8_t jump[6] = {0xe8, 0, 0, 0, 0, 0x90};
        const uint32_t rel = stub - (t.at + 5);
        std::memcpy(jump + 1, &rel, 4);
        patch(t.at, {t.from, t.length}, {jump, t.length});
        stub += 16;
    }
    patch_bytes(0x485400, {0x89, 0x1d, 0x64, 0xc6, 0x57, 0x00, 0x89, 0x1d, 0x60, 0xc6, 0x57, 0x00}, {0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90, 0x90});
}
} // namespace

bool merges_only_moves() { return !has_program() || ref<uint8_t>(0x525e95) == 0x33; }     // see the patch below

void install_input() {
    // Merge only mouse moves in the input ring; the original also overwrote queued button presses.
    patch_bytes(0x525e95, {0x8b, 0x44, 0x24, 0x24, 0x33, 0xd2, 0x3b, 0xc2, 0x75, 0x30}, {0x33, 0xd2, 0x81, 0xfd, 0x00, 0x02, 0x00, 0x00, 0x75, 0x30});
    g_set_pointer = hook(0x527e20, "set pointer", set_pointer, 16, 7);
    g_process_input = hook(0x525fd0, "process input", process_input, 12, 5);
    if (has_program()) install_atomic_distance();
}
} // namespace pc2::game
