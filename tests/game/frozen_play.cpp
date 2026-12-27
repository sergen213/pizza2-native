// Plays a saved game in one thread, with a clock that only this program moves and random numbers from a fixed seed, and saves it again:
//     PC2_GAME_DIR=... frozen_play <saved game> <result> [hours] [seed]
// The same program gives the same bytes every time, so two builds can be compared after work that must not change the game: cmp a.piz b.piz.
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iostream>
#include <utility>
#include <sys/wait.h>
#include <unistd.h>
#include "live_game.h"
#include "sim/archives.h"
#include "sim/city.h"
#include "sim/clock.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/game_start.h"
#include "sim/game_windows.h"
#include "sim/gui_menu.h"
#include "sim/host.h"
#include "sim/items.h"
#include "sim/lock.h"
#include "sim/messages.h"
#include "sim/program.h"
#include "sim/restaurant.h"
#include "sim/rivals.h"
#include "sim/sound.h"
#include "sim/timers.h"
#include "sim/window_ports.h"

using namespace pc2;
namespace fs = std::filesystem;
namespace {
constexpr guest::addr kNew = 0x54e221, kLoadGame = 0x4a0b80, kSaveGame = 0x487520, kPhaseOfStep = 0x57c68c, kTimeGetTime = 0x55c294;
constexpr uint32_t kSlot = 999, kNobody = 0xffff'ffff;
guest::addr g_new;
void new_and_empty(guest::Call& c) {                    // what was in the memory before depends on the threads that ran until now
    c.r.eax = guest::call(g_new, {c.args[0]});
    if (c.r.eax) std::memset(guest::ptr(c.r.eax), 0, c.args[0]);
}

// Does the work of all threads in turn while the clock waits for its next step.
class World final : public sim::ClockPorts {
public:
    World(uint32_t hours, int64_t now_ms) : left_(hours), now_(now_ms) {}
    uint32_t game_ms() override { return uint32_t(now_); }
    uint32_t real_ms() override { return uint32_t(now_); }
    void nap() override { game().clock().resume(); }
    // Drawing starts decorations by chance, and which ones wait depends on the time before.
    void step_done() override {
        const uint32_t before = std::exchange(sim::host().random_state(), 1);
        sim::change_to_next_view(game());
        sim::window_ports().menu().run_once(true);
        sim::host().random_state() = before;
    }
    void post(sim::ClockEvent e) override {
        if (e != sim::ClockEvent::Hour) return;
        game().end_hour();
        if (!--left_) game().clock().request_stop();
    }
    bool wait_game_ms(uint32_t ms) override {
        constexpr int64_t kSlice = 50, kStep = 200, kTurn = 100;
        for (const int64_t end = now_ + ms; now_ < end;) {
            now_ = std::min(end, now_ + kSlice);
            game::stop_game_time(now_ * 1'000'000);
            if (now_ >= next_step_) { next_step_ = now_ + kStep; sim::step_game(); }
            if (now_ >= next_turn_) { next_turn_ = now_ + kTurn; computer_player(); }
        }
        return false;
    }
private:
    static sim::Game& game() { return sim::game(); }
    void computer_player() {                            // the inside of Rivals::run()
        constexpr int kTurnsBetweenChanges = 10;
        sim::Rivals& r = *game().rivals();
        r.thread() = sim::host().thread_id();
        game().rivals_act() = 1;
        r.notice_state(player_);
        if (r.rival(player_).is_computer() == 1) r.take_turn(player_);
        player_ = (player_ + 1) % sim::Rivals::kPlayers;
        if (++turns_ % kTurnsBetweenChanges == 0) for (int32_t i = 0; i < game().company_count(); ++i) {
            sim::Company* const c = game().company_or_none(i);
            if (!c) continue;
            for (int32_t n = c->restaurants().count; n-- > 0;)
                if (sim::Restaurant* const place = c->restaurants().at<sim::Restaurant>(n); place && place->wait_for_empty_room()) game().remove_restaurant(*place);
        }
        r.thread() = kNobody;
        game().rivals_act() = 0;                        // also after Rivals::step_aside()
    }
    uint32_t left_;
    int64_t now_, next_step_ = 0, next_turn_ = 0;
    int32_t player_ = 0;
    int turns_ = 0;
};
int play(uint32_t hours, uint32_t seed) {
    constexpr int64_t kNow = 10'000'000;
    game::stop_game_time(kNow * 1'000'000);
    // The windows have the same clock: letters slide to their places, and a saved game knows how far they are.
    guest::ref<guest::addr>(kTimeGetTime) = guest::make_thunk("timeGetTime", [](guest::Call& c) { c.r.eax = uint32_t(game::game_time_ns() / 1'000'000); }, 0);
    sim::Game& g = sim::game();
    g.windows_act() = g.rivals_act() = g.figures_act() = 0;
    g.rivals()->is_thinking() = 0;
    g.rivals()->thread() = kNobody;
    sim::window_ports().menu().thread = sim::host().thread_id();
    sim::host().random_state() = seed;
    const auto path = guest::strdup("Save\\Games\\save_999.piz");
    const auto show = [&g](sim::Game::View view) {
        g.next_view() = view;
        sim::change_to_next_view(g);
    };
    show(sim::Game::SystemView);                            // the other views point to objects that go away
    if (!guest::call(kLoadGame, {path})) return 3;
    show(sim::Game::CityView);
    g.rivals()->go_on_thinking();
    g.paused() = 0;
    sim::host().random_state() = seed;
    guest::ref<int32_t>(kPhaseOfStep) = 0;
    sim::window_ports().sound().random_thread() = sim::host().thread_id();   // else the first sound takes a seed from the time
    World world(hours, kNow);
    g.clock().stop = 0;
    g.clock().resume();
    if (hours) sim::run_clock(g.clock(), world);
    g.paused() = 1;
    for (sim::Message* m : sim::items<sim::Message>(g.messages().all())) m->owner = nullptr;    // an address, which means nothing in a file
    return guest::thiscall(kSaveGame, live::Game::object(), {guest::strdup("frozen"), kSlot}) ? 0 : 4;
}
// Two things in the file say nothing about the game: when it was saved, and where the objects of the computer players were in memory.
void forget_time_and_addresses(const fs::path& file) {
    constexpr int kSavedAt = 0xd8, kTimeBytes = 16, kEndOfCompanies = 0x104, kPointers = 0x30, kPointerBytes = 8;    // Rival::player(), company()
    std::fstream f(file, std::ios::in | std::ios::out | std::ios::binary);
    const auto erase = [&](int32_t at, int bytes) { f.seekp(at); f.write(std::string(size_t(bytes), 0).data(), bytes); };
    int32_t rivals = 0;
    f.seekg(kEndOfCompanies);
    f.read(reinterpret_cast<char*>(&rivals), sizeof rivals);
    erase(kSavedAt, kTimeBytes);
    for (int p = 0; p < sim::Rivals::kPlayers; ++p) erase(rivals + 4 + p * int(sim::Rival::kBytes) + kPointers, kPointerBytes);
}
// No other thread may hold a lock at this moment, as it does not exist in the copy.
pid_t copy_and_play(uint32_t hours, uint32_t seed) {
    sim::Game& g = sim::game();
    const sim::Locked timers(g.timers().lock);
    const live::NoStep nobody;
    const sim::Locked figures(g.figures_lock()), drawing(g.drawing_lock()), map(g.map_lock()), windows(*sim::window_ports().menu().lock),
        files(sim::program().files->lock), map_files(sim::program().map_files->lock);
    const pid_t copy = fork();
    if (!copy) _exit(play(hours, seed));
    return copy;
}
} // namespace

int main(int n, char** a) {
    const char* const original = std::getenv("PC2_GAME_DIR");
    if (n < 3 || !original) { std::cerr << "PC2_GAME_DIR=... frozen_play <saved game> <result> [hours] [seed]\n"; return 2; }
    const uint32_t hours = n > 3 ? uint32_t(std::atoi(a[3])) : 24, seed = n > 4 ? uint32_t(std::atoi(a[4])) : 1;
    const fs::path dir = fs::temp_directory_path() / ("pc2-frozen-" + std::to_string(getpid())), saves = dir / "Save" / "Games", file = saves / "save_999.piz";
    fs::create_directories(saves);
    fs::copy_file(a[1], file);
    auto& game = *new live::Game;                       // threads of it run until the process ends
    int result = 1;
    if (!game.start(original, dir) || !game.new_game()) std::cerr << "the game does not start: " << game.error << "\n";
    else {
        g_new = guest::hook(kNew, "new, always empty", new_and_empty, 0);
        const auto year = [] () -> uint16_t& { return sim::game().clock().year; };
        year() = 60'000;                                // only the loaded game has another one
        game::request_quick_load();
        if (live::Game::wait([&] { return live::Game::running() && live::Game::view() == 1 && year() != 60'000; }, 60'000)) {
            static struct { uint32_t hours, seed; int* result; std::atomic<bool> done{false}; } job;
            job.hours = hours; job.seed = seed; job.result = &result;
            const guest::addr work = guest::make_thunk("play in a copy", [](guest::Call&) {
                const pid_t copy = copy_and_play(job.hours, job.seed);
                int status = 0;
                waitpid(copy, &status, 0);
                *job.result = WIFEXITED(status) ? WEXITSTATUS(status) : 5;
                job.done = true;
            }, 4);
            guest::create_thread(work, 0, 0, false, nullptr);
            live::Game::wait([] { return job.done.load(); }, 1'800'000);
            if (!result) {
                fs::copy_file(file, a[2], fs::copy_options::overwrite_existing);
                forget_time_and_addresses(a[2]);
            }
            else std::cerr << "the copy ended with " << result << "\n";
        }
    }
    std::error_code ec;
    fs::remove_all(dir, ec);
    std::cout.flush();
    _exit(result);
}
