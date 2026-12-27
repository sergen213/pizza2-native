// Redraw rate, input latency and game speed. Background and measurements: docs/timing-analysis.md and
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

uint32_t g_input_event;
bool g_plays_opening = true;

bool input_pending() {
    const sim::gui::MenuSystem* const menu = menu_system();
    return menu && menu->input_first != menu->input_end;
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
uint32_t wait_or_input(std::span<const uint32_t> handles, uint32_t ms) {
    if (input_pending()) return kWaitTimeout;
    std::array<uint32_t, 3> all;
    std::ranges::copy(handles, all.begin());
    all[handles.size()] = g_input_event;
    const uint32_t r = wait_objects({all.data(), handles.size() + 1}, false, ms);
    return r == handles.size() ? kWaitTimeout : r;
}

// ---- city redraw ---------------------------------------------------------------------------------------------
constexpr int kUsualDecorationChance = 59;
constexpr int kOriginalPeriodMs = 83, kMostDecorationChance = 126;
std::atomic<int> g_period{kUsualPeriodMs};
int g_applied = 0; // timer thread only
std::atomic<int> g_decoration_chance{kUsualDecorationChance};
addr g_redraw;
std::atomic<uint64_t> g_redraws{0}, g_redraw_ns{0}, g_redraw_max{0};

// The window can ask for every redraw, so that it comes in time for a refresh of the screen. As long as it does, the timer's own turns are far
// apart and only a reserve.
constexpr int kReservePeriodMs = 100;
uint32_t g_ask_event;
std::atomic<bool> g_asked{false};
std::atomic<int64_t> g_asked_at{-1'000'000'000};        // real
bool window_asks() { return real_ns() - g_asked_at < int64_t(kReservePeriodMs) * 1'000'000; }
// The game's thread for its timers is about to look at them.
void answer_window(sim::Timers& timers) {
    if (!g_asked.exchange(false)) return;
    const sim::Locked all(timers.lock);
    for (sim::Timer* t = timers.first.get(); t; t = t->next.get()) if (t->function == function::kDrawGame) t->left = 0;
}
// The original draws every 83 ms and lets a decoration start with 59 of 10,000 (cmp eax, 60 at 0x4ee306). Here the time between two redraws is not
// always the same and the chance less than some whole numbers: the part that is missing is added to the next one.
void set_decoration_chance_for_time() { // timer thread
    static int64_t last = game_time_ns();
    static double rest = 0;
    const int64_t now = game_time_ns(), passed = now - std::exchange(last, now);
    if (!window_asks()) return;                         // apply_period() has set it
    const double chance = rest + double(kUsualDecorationChance) * double(passed) / (kOriginalPeriodMs * 1e6);
    const int whole = int(std::clamp(chance, 0.0, double(kMostDecorationChance)));
    rest = std::clamp(chance - whole, 0.0, 1.0);        // a long pause is not made up for
    g_decoration_chance = whole;
}

// The timer runs on game time, so its period grows with the speed. Called inside the callback: this thread then owns
// the timer list.
void apply_period() {
    const int want = std::max(1, int(std::lround((window_asks() ? kReservePeriodMs : g_period.load()) * speed())));
    sim::Game* const game = game_or_none();
    if (!game) return;
    for (sim::Timer* t = game->timers().first.get(); t; t = t->next.get())
        if (t->function == function::kDrawGame) t->period = want;
    if (want == g_applied) return;
    g_applied = want;
    g_decoration_chance = std::clamp(int(std::lround(double(kUsualDecorationChance) * want / kOriginalPeriodMs)), 1, kMostDecorationChance);
}
void redraw(Call& c) {
    const int64_t from = real_ns();
    town_drawing_began = from;
    set_decoration_chance_for_time();
    c.r.eax = call(g_redraw, {c.args[0]});
    const uint64_t took = uint64_t(real_ns() - from);
    town_drawing_took = int64_t(took);
    ++g_redraws;
    g_redraw_ns += took;
    if (took > g_redraw_max) g_redraw_max = took;
    apply_period();
}

// ---- speed keys ------------------------------------------------------------------------------------------------
// The game's own callback only receives keys that no text field or window took.
addr g_callback;
void menu_callback(Call& c) {
    if (sim::gui::Note(c.args[2]) == sim::gui::Note::Key && c.args[3] >= '1' && c.args[3] <= '4' && in_game()) set_speed(1 << (c.args[3] - '1'));
    c.r.eax = call(g_callback, {c.args[0], c.args[1], c.args[2], c.args[3]});
}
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
bool time_jumps() { return g_jumps; }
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
bool wait_game_time(uint32_t handle, uint32_t ms) {
    sim::Game* const game = g_ask_event ? game_or_none() : nullptr;
    if (!game || game->timers().event != handle) return game_wait({&handle, 1}, ms) != kWaitTimeout || has_exited();
    const uint32_t either[] = {handle, g_ask_event};
    const uint32_t result = game_wait(either, ms);
    answer_window(game->timers());
    return result != kWaitTimeout || has_exited();
}
void ask_for_town() {
    g_asked_at = real_ns();
    g_asked = true;
    if (const auto e = handles().as<EventObject>(g_ask_event)) e->set();
}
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
    g_ask_event = handles().add(new EventObject(false, false));
    install_input();
    g_redraw = hook(function::kDrawGame, "redraw", redraw, 0);
    g_plays_opening = !s.skip_intro;
    if (s.speed_keys) g_callback = hook(function::kGameEvent, "menu callback", menu_callback, 0);
}
} // namespace pc2::game
