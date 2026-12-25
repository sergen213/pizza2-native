// Makes the original wait and run like src/game does it with native code: speed of the game, input without delay, quick saving. And repairs what a test
// would stumble over.
#include <algorithm>
#include <chrono>
#include <cstring>
#include <thread>
#include <utility>
#include "game/game.h"
#include "game/internal.h"
#include "system.h"

namespace pc2::original_program {
using namespace guest;
namespace {
// Import slots of the executable; the replacement sees every caller, including cached function pointers.
constexpr addr kWaitForMultipleObjects = 0x55c088, kSleep = 0x55c08c, kWaitForSingleObject = 0x55c090, kDispatchMessageA = 0x55c1e0, kTimeGetTime = 0x55c294;
addr g_sleep, g_dispatch, g_set_pointer;

uint32_t timeGetTime() {
    switch (caller_address()) { // return addresses
    case 0x403c5b: case 0x403c92:                                                       // callback timers
    case 0x4dd30f: case 0x4dd379: case 0x4dd38e:                                        // world clock; its autosave minute stays real
    case 0x4f70c4: case 0x4f710d: case 0x4f713c:                                        // computer players
    case 0x4d35c1: case 0x4f2717: case 0x507900: case 0x507a4d: case 0x507b0b: case 0x534191: case 0x534201: // sprite movement
        return uint32_t(game::game_time_ns() / 1'000'000);
    default: return win32::now_ms();
    }
}
// Millisecond waits would round 12.5 ms up to 13 and cost computer players 5 % of their turns at 8x.
void game_sleep(uint32_t ms) {
    static const uint32_t never = handles().add(new EventObject(true, false));
    if (game::time_jumps()) { game::wait_game_time(never, ms); return; }
    const int64_t end = game::game_time_ns() + int64_t(ms) * 1'000'000;
    for (int64_t left; (left = end - game::game_time_ns()) > 0 && !has_exited();)
        std::this_thread::sleep_for(std::chrono::nanoseconds(std::min(int64_t(double(left) / game::speed()) + 1, int64_t(50'000'000))));
}
uint32_t WaitForSingleObject(uint32_t h, uint32_t ms) {
    switch (caller_address()) {
    case 0x403cab:
        ref<uint8_t>(0x4ee308) = uint8_t(game::decoration_chance() + 1);   // cmp eax, 60 at 0x4ee306: how often a decoration starts
        [[fallthrough]];
    case 0x4dd3a3: return game::wait_game_time(h, ms) ? 0 : kWaitTimeout;
    case 0x405381: return game::wait_in_main_menu() ? 0 : kWaitTimeout;
    default: return wait_objects({&h, 1}, false, ms);
    }
}
uint32_t WaitForMultipleObjects(uint32_t n, const uint32_t* h, uint32_t all, uint32_t ms) {
    if (caller_address() != 0x404e57 || n != 2) return wait_objects({h, n}, all, ms);
    return game::wait_in_game() ? 0 : kWaitTimeout;
}
void Sleep(uint32_t ms) {
    switch (caller_address()) {
    case 0x4f7136: game_sleep(ms); return;
    case 0x406e52: case 0x498869: case 0x49ee6b: case 0x526ca3: game::wait_for_input(ms); return; // modal dialogs, one event per pass
    default: call(g_sleep, {game::time_jumps() ? std::min(ms, 1u) : ms});     // somebody looks again and again whether another thread is ready
    }
}
uint32_t DispatchMessageA(uint32_t message) {
    const uint32_t r = call(g_dispatch, {message});
    game::input_arrived();
    return r;
}
addr replace_import(addr slot, addr thunk) { return std::exchange(ref<addr>(slot), thunk); }
template <size_t N> void patch_bytes(addr at, const uint8_t (&from)[N], const uint8_t (&to)[N]) { patch(at, from, to); }

// void MenuSystem::set_pointer(x, y, purge, notify), 0x527e20
void set_pointer(Call& c) {
    switch (c.r.eip) {
    case 0x489745: case 0x48961b: return; // each move of a drag, and its start
    default: c.r.eax = thiscall(g_set_pointer, c.r.ecx, {c.args[0], c.args[1], c.args[2], c.args[3]});
    }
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
    const addr code = alloc_code(std::size(takes) * 16);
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

void change_waiting() {
    replace_import(kTimeGetTime, stdcall_thunk<timeGetTime>("timeGetTime"));
    replace_import(kWaitForSingleObject, stdcall_thunk<WaitForSingleObject>("WaitForSingleObject"));
    replace_import(kWaitForMultipleObjects, stdcall_thunk<WaitForMultipleObjects>("WaitForMultipleObjects"));
    g_sleep = replace_import(kSleep, stdcall_thunk<Sleep>("Sleep"));
    g_dispatch = replace_import(kDispatchMessageA, stdcall_thunk<DispatchMessageA>("DispatchMessageA"));
    // Merge only mouse moves in the input ring; the original also overwrote queued button presses.
    patch_bytes(0x525e95, {0x8b, 0x44, 0x24, 0x24, 0x33, 0xd2, 0x3b, 0xc2, 0x75, 0x30}, {0x33, 0xd2, 0x81, 0xfd, 0x00, 0x02, 0x00, 0x00, 0x75, 0x30});
    g_set_pointer = guest::hook(0x527e20, "set pointer", set_pointer, 16);
    install_atomic_distance();
    if (!game::plays_opening()) { // the two film calls in WinMain; the caller cleans the stack
        patch_bytes(0x404196, {0xe8, 0x35, 0xa8, 0x0c, 0x00}, {0x90, 0x90, 0x90, 0x90, 0x90});
        patch_bytes(0x4041b1, {0xe8, 0x1a, 0xa8, 0x0c, 0x00}, {0x90, 0x90, 0x90, 0x90, 0x90});
    }
}
} // namespace pc2::original_program
