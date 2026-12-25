// Redraw rate, input latency, lost clicks and game speed. Background and measurements: docs/timing-analysis.md and
// docs/input-analysis.md.
#include "game/game.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <set>
#include <thread>
#include <utility>
#include "core/log.h"
#include "game/internal.h"
#include "runtime/sync.h"
#include "win32/internal.h"

namespace pc2::game {
using namespace guest;
namespace {
int64_t real_ns() { return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }

// ---- game clock: continuous and monotonic across speed changes -------------------------------------------
std::mutex g_clock_mutex;
int64_t g_base = 0, g_since = real_ns();
double g_speed = 1;

// Import slots of the executable; the replacement sees every caller, including cached function pointers.
constexpr addr kWaitForMultipleObjects = 0x55c088, kSleep = 0x55c08c, kWaitForSingleObject = 0x55c090, kDispatchMessageA = 0x55c1e0, kTimeGetTime = 0x55c294;
addr g_sleep, g_dispatch;
uint32_t g_input_event;
bool g_plays_opening = true;
constexpr addr kProgramEnds = 0x57c0d8, kWakesLoop = 0x57c5ac;         // events of the program

bool input_pending() {
    const addr menu = ref<addr>(kMenu);
    return menu && ref<uint32_t>(menu + 0x32b4) != ref<uint32_t>(menu + 0x32b8);
}

uint32_t timeGetTime() {
    switch (caller_address()) { // return addresses
    case 0x403c5b: case 0x403c92:                                                       // callback timers
    case 0x4dd30f: case 0x4dd379: case 0x4dd38e:                                        // world clock; its autosave minute stays real
    case 0x4f70c4: case 0x4f710d: case 0x4f713c:                                        // computer players
    case 0x4d35c1: case 0x4f2717: case 0x507900: case 0x507a4d: case 0x507b0b: case 0x534191: case 0x534201: // sprite movement
        return uint32_t(game_time_ns() / 1'000'000);
    default: return win32::now_ms();
    }
}
// ---- as fast as the computer can: for tests ----------------------------------------------------------------
// Time stands still while a thread that lives by it works. When all of them wait, it jumps to the end of the shortest wait. So nobody
// has less time for his work than in the real game, however fast it is.
std::atomic<bool> g_jumps{false};
std::condition_variable g_jumped;                       // these belong to g_clock_mutex
std::multiset<int64_t> g_waits;                         // when they end
int g_waiters = 0;                                      // threads that live by game time
std::chrono::steady_clock::time_point g_last_jump;
struct Waiter {
    Waiter() { std::lock_guard l(g_clock_mutex); ++g_waiters; }
    ~Waiter() { { std::lock_guard l(g_clock_mutex); --g_waiters; } g_jumped.notify_all(); }
};
// kWaitTimeout: the time has come, or it does not jump any more.
uint32_t wait_for_jump(std::span<const uint32_t> handles, int64_t end) {
    using namespace std::chrono_literals;
    constexpr auto kPatience = 50ms;                    // somebody waits for something else, the clock during a pause for example
    static thread_local const Waiter waiter;
    std::unique_lock l(g_clock_mutex);
    const auto mine = g_waits.insert(end);
    uint32_t result = kWaitTimeout;
    while (g_jumps && g_base < end && !has_exited()) {
        if (!handles.empty()) {
            l.unlock();
            result = wait_objects(handles, false, 0);
            l.lock();
            if (result != kWaitTimeout || g_base >= end) break;
        }
        const auto now = std::chrono::steady_clock::now();
        if (int64_t(g_waits.size()) < g_waiters && now - g_last_jump < kPatience) { g_jumped.wait_for(l, 5ms); continue; }
        if (*g_waits.begin() <= g_base) { g_jumped.wait_for(l, 5ms); continue; }       // that thread has not begun yet
        g_base = *g_waits.begin();
        g_last_jump = now;
        g_jumped.notify_all();
    }
    g_waits.erase(mine);
    return result;
}

// Waits ms of game time. Short slices let a speed change act at once.
uint32_t game_wait(std::span<const uint32_t> handles, uint32_t ms) {
    const int64_t end = game_time_ns() + int64_t(ms) * 1'000'000;
    for (;;) {
        if (g_jumps) if (const uint32_t r = wait_for_jump(handles, end); r != kWaitTimeout || has_exited()) return r;
        const int64_t left = end - game_time_ns();
        const uint32_t slice = left <= 0 ? 0 : uint32_t(std::clamp(std::ceil(double(left) / speed() / 1e6), 1.0, 50.0));
        const uint32_t r = wait_objects(handles, false, slice);
        if (r != kWaitTimeout || !slice || has_exited()) return r;
    }
}
// Millisecond waits would round 12.5 ms up to 13 and cost computer players 5 % of their turns at 8x.
void game_sleep(uint32_t ms) {
    if (g_jumps) { game_wait({}, ms); return; }
    const int64_t end = game_time_ns() + int64_t(ms) * 1'000'000;
    for (int64_t left; (left = end - game_time_ns()) > 0 && !has_exited();)
        std::this_thread::sleep_for(std::chrono::nanoseconds(std::min(int64_t(double(left) / speed()) + 1, int64_t(50'000'000))));
}
uint32_t wait_or_input(std::span<const uint32_t> handles, uint32_t ms) {
    if (input_pending()) return kWaitTimeout;
    std::array<uint32_t, 3> all;
    std::ranges::copy(handles, all.begin());
    all[handles.size()] = g_input_event;
    const uint32_t r = wait_objects({all.data(), handles.size() + 1}, false, ms);
    return r == handles.size() ? kWaitTimeout : r;
}
uint32_t WaitForSingleObject(uint32_t h, uint32_t ms) {
    switch (caller_address()) {
    case 0x403cab: case 0x4dd3a3: return game_wait({&h, 1}, ms);
    case 0x405381: main_menu_pass(); return wait_or_input({&h, 1}, ms);
    default: return wait_objects({&h, 1}, false, ms);
    }
}
uint32_t WaitForMultipleObjects(uint32_t n, const uint32_t* h, uint32_t all, uint32_t ms) {
    if (caller_address() != 0x404e57 || n != 2) return wait_objects({h, n}, all, ms);
    main_loop_pass();
    return wait_or_input({h, n}, ms); // 0 = quit; every other result continues the loop
}
void Sleep(uint32_t ms) {
    switch (caller_address()) {
    case 0x4f7136: game_sleep(ms); return;
    case 0x406e52: case 0x498869: case 0x49ee6b: case 0x526ca3: wait_or_input({}, ms); return; // modal dialogs, one event per pass
    default: call(g_sleep, {g_jumps ? std::min(ms, 1u) : ms});     // somebody looks again and again whether another thread is ready
    }
}
uint32_t DispatchMessageA(uint32_t message) {
    const uint32_t r = call(g_dispatch, {message});
    input_arrived();
    return r;
}

// ---- city redraw ---------------------------------------------------------------------------------------------
std::atomic<int> g_period{16};
int g_applied = 0; // timer thread only
std::atomic<int> g_decoration_chance{59};
addr g_redraw;
std::atomic<uint64_t> g_redraws{0}, g_redraw_ns{0}, g_redraw_max{0};

// The timer runs on game time, so its period grows with the speed. Called inside the callback: this thread then owns
// the timer list.
void apply_period() {
    const int want = std::max(1, int(std::lround(g_period * speed())));
    const addr game = ref<addr>(kGame);
    if (!game) return;
    for (addr t = ref<addr>(game + 0x2d1c + 0xc); t; t = ref<addr>(t + 0x14))
        if (ref<addr>(t) == 0x485120) ref<int32_t>(t + 8) = want;
    if (want == g_applied) return;
    g_applied = want;
    // Decorations start with probability 59/10000 per redraw at the original 83 ms (cmp eax, 60 at 0x4ee306).
    g_decoration_chance = std::clamp(int(std::lround(59.0 * want / 83)), 1, 126);
    if (has_program()) ref<uint8_t>(0x4ee308) = uint8_t(g_decoration_chance + 1);
}
void redraw(Call& c) {
    const int64_t from = real_ns();
    c.r.eax = call(g_redraw, {c.args[0]});
    const uint64_t took = uint64_t(real_ns() - from);
    ++g_redraws;
    g_redraw_ns += took;
    if (took > g_redraw_max) g_redraw_max = took;
    apply_period();
}

// ---- speed keys ------------------------------------------------------------------------------------------------
// The game's own callback only receives keys that no text field or window took.
addr g_callback;
void menu_callback(Call& c) {
    if (c.args[2] == 0xe && c.args[3] >= '1' && c.args[3] <= '4' && in_game()) set_speed(1 << (c.args[3] - '1'));
    c.r.eax = call(g_callback, {c.args[0], c.args[1], c.args[2], c.args[3]});
}
addr replace_import(addr slot, addr thunk) { return std::exchange(ref<addr>(slot), thunk); }
template <size_t N> void patch_bytes(addr at, const uint8_t (&from)[N], const uint8_t (&to)[N]) { patch(at, from, to); }
} // namespace

int64_t game_time_ns() { std::lock_guard l(g_clock_mutex); return g_jumps ? g_base : g_base + int64_t(double(real_ns() - g_since) * g_speed); }
void let_time_jump(bool on) {
    std::lock_guard l(g_clock_mutex);
    if (on == g_jumps) return;
    const int64_t now = real_ns();
    if (on) g_base += int64_t(double(now - g_since) * g_speed);
    g_since = now;
    g_jumps = on;
}
void stop_game_time(int64_t ns) {
    std::construct_at(&g_clock_mutex);          // a thread that is not in this copy of the process may have held it
    g_base = ns;
    g_speed = 0;
}
double speed() { std::lock_guard l(g_clock_mutex); return g_speed; }
void set_speed(double multiplier) {
    multiplier = std::clamp(multiplier, 0.25, 8.0);
    {
        std::lock_guard l(g_clock_mutex);
        if (multiplier == g_speed) return;
        const int64_t now = real_ns();
        g_base += int64_t(double(now - g_since) * g_speed);
        g_since = now;
        g_speed = multiplier;
    }
    log::info(log::Cat::App, "game speed {}x", multiplier);
}
bool wait_game_time(uint32_t handle, uint32_t ms) { return game_wait({&handle, 1}, ms) != kWaitTimeout || has_exited(); }
void wait_for_input(uint32_t ms) { wait_or_input({}, ms); }
void input_arrived() { if (input_pending()) if (const auto e = handles().as<EventObject>(g_input_event)) e->set(); }
bool wait_in_main_menu() {
    main_menu_pass();
    return wait_or_input({&ref<uint32_t>(kProgramEnds), 1}, 10) == 0;
}
bool wait_in_game() {
    main_loop_pass();
    const uint32_t events[] = {ref<uint32_t>(kProgramEnds), ref<uint32_t>(kWakesLoop)};
    return wait_or_input(events, 20) == 0;
}
bool plays_opening() { return g_plays_opening; }
int decoration_chance() { return g_decoration_chance; }
void set_redraw_period(int ms) { g_period = std::clamp(ms, 1, 1000); }
RedrawStats redraw_stats(bool reset) {
    if (reset) return {g_redraws.exchange(0), g_redraw_ns.exchange(0), g_redraw_max.exchange(0)};
    return {g_redraws, g_redraw_ns, g_redraw_max};
}

void install_timing(const Settings& s) {
    { std::lock_guard l(g_clock_mutex); g_base = int64_t(win32::now_ms()) * 1'000'000; g_since = real_ns(); g_speed = 1; }
    g_input_event = handles().add(new EventObject(false, false));
    replace_import(kTimeGetTime, stdcall_thunk<timeGetTime>("timeGetTime"));
    replace_import(kWaitForSingleObject, stdcall_thunk<WaitForSingleObject>("WaitForSingleObject"));
    replace_import(kWaitForMultipleObjects, stdcall_thunk<WaitForMultipleObjects>("WaitForMultipleObjects"));
    g_sleep = replace_import(kSleep, stdcall_thunk<Sleep>("Sleep"));
    g_dispatch = replace_import(kDispatchMessageA, stdcall_thunk<DispatchMessageA>("DispatchMessageA"));
    install_input();
    g_redraw = hook(0x485120, "redraw", redraw, 0, 10);
    g_plays_opening = !s.skip_intro;
    if (s.skip_intro) { // the two film calls in WinMain; the caller cleans the stack
        patch_bytes(0x404196, {0xe8, 0x35, 0xa8, 0x0c, 0x00}, {0x90, 0x90, 0x90, 0x90, 0x90});
        patch_bytes(0x4041b1, {0xe8, 0x1a, 0xa8, 0x0c, 0x00}, {0x90, 0x90, 0x90, 0x90, 0x90});
    }
    if (s.speed_keys) g_callback = hook(0x4058d0, "menu callback", menu_callback, 0, 7);
}
} // namespace pc2::game
