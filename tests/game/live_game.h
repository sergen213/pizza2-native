#pragma once
// Runs the user's own game inside the test process, without a window or sound. One session per process.
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include "app/keys.h"
#include "app/script.h"
#include "app/session.h"
#include "game/game.h"
#include "game/internal.h"
#include "runtime/guest.h"
#include "sim/lock.h"
#include "sim/object.h"

namespace pc2::live {
using guest::ref;
using ms = std::chrono::milliseconds;
using clock = std::chrono::steady_clock;

struct Host : win32::Host {
    app::FrameStore frames;
    std::atomic<int> warps{0};
    std::atomic<int> boxes{0};
    std::atomic<void (*)()> on_picture{nullptr};                    // on the thread that shows it, mostly that of the main loop
    void present(const win32::Frame& f) override {
        frames.store(f.pixels, f.width, f.height, f.pitch);
        if (const auto call = on_picture.load()) call();
    }
    void set_cursor(uint32_t) override {}
    void warp_mouse(int, int) override { ++warps; }
    int message_box(std::string_view, std::string_view, uint32_t) override { ++boxes; return 1; }
};

class Game {
public:
    Host host;
    Settings settings;
    std::filesystem::path save_dir;
    std::string error;
    std::function<bool(const app::SessionOptions&, win32::Host&, std::string&)> start_game = app::start_game;   // the comparisons start the original program
    bool opening_films = false;

    bool start(const std::filesystem::path& game_dir, const std::filesystem::path& saves) {
        setenv("SDL_AUDIO_DRIVER", "dummy", 1);
        app::SessionOptions o;
        settings.game_dir = game_dir;
        settings.skip_intro = !opening_films;
        save_dir = o.save_dir = o.paths.config = o.paths.data = saves;
        o.settings = settings;
        return start_game(o, host, error);
    }
    static bool wait(const std::function<bool()>& done, int timeout_ms) {
        for (const auto end = clock::now() + ms(timeout_ms); clock::now() < end; std::this_thread::sleep_for(ms(5))) {
            if (done()) return true;
            if (guest::has_exited()) return false;
        }
        return done();
    }
    static void pause(int t) { std::this_thread::sleep_for(ms(t)); }
    static uint32_t object() { return ref<uint32_t>(game::kGame); }
    static uint32_t view() { return object() ? uint32_t(ref<sim::Game>(object()).view()) : 0; }
    static bool menu_ready() { return ref<uint32_t>(0x57c5b8) == 0x15 && ref<uint32_t>(0x56386c) == 0; }
    static bool running() { return game::in_game() && ref<uint32_t>(ref<uint32_t>(object() + 0x94) + 0x1c); }
    // Five-minute steps since the year 0 of the game's calendar.
    static int64_t steps() {
        const uint32_t c = ref<uint32_t>(object() + 0x94);
        return ((ref<uint16_t>(c + 4) * 4 + ref<uint8_t>(c + 0x18)) * 96 + ref<uint8_t>(c + 0x19)) * 3 + ref<uint32_t>(c + 0x10) % 3;
    }
    void click(int x, int y, win32::Button b = win32::Button::Left) {
        win32::post_mouse_move(x, y); pause(40);
        win32::post_mouse_button(b, true, x, y); pause(60);
        win32::post_mouse_button(b, false, x, y); pause(60);
    }
    void key(const char* name) {
        const auto k = app::from_name(name);
        win32::post_key(k->vk, k->scan, k->extended, true, false); pause(40);
        win32::post_key(k->vk, k->scan, k->extended, false, false); pause(40);
    }
    bool shot(const std::filesystem::path& file) { app::Picture p; return host.frames.take(p) && app::save_picture(p, file); }
    bool to_menu() { return wait(menu_ready, 60'000) && (pause(1000), true); }
    // Berlin, one rival, otherwise the proposed values (scripts/reference/paths/_free-game.json).
    bool new_game() {
        if (!to_menu()) return false;
        click(698, 68); pause(800);
        click(698, 571); pause(1000);
        click(698, 571);
        return wait(running, 60'000);
    }
};
// A copy of the game consists of the calling thread only. If another thread is in the middle of a step at that moment, the copy
// waits for its locks and flags for ever. The threads that draw and that play for the computer mark a step in three flags of the
// game, which they only set under its lock: while this holds the lock and all are 0, no step runs and none begins. One exception: a
// computer player who lets the others go on in the middle of his turn (Rivals::step_aside) takes his flag again without the lock, so
// nobody may be in his turn either.
struct NoStep {
    static constexpr uint32_t kIsThinking = 0x38;   // Rivals::is_thinking()
    sim::Lock& lock = *guest::ref<sim::Ptr<sim::Lock>>(Game::object() + 0x23c);
    bool holds = false;
    NoStep() { while (!try_once()) Game::pause(1); }
    // For the thread of the windows. It must not wait for the others here, as they may wait for it: look at holds, and come again later. Its own
    // flag does not count.
    explicit NoStep(std::try_to_lock_t) { try_once(true); }
    ~NoStep() { if (holds) lock.leave(); }
    NoStep(const NoStep&) = delete;
private:
    bool try_once(bool is_window_thread = false) {
        lock.enter();
        const guest::addr game = Game::object(), rivals = guest::ref<guest::addr>(game + 0x90);
        const auto is_set = [](guest::addr flag) { return guest::ref<int32_t>(flag) != 0; };
        holds = (is_window_thread || !is_set(game + 0x24c)) && !is_set(game + 0x250) && !is_set(game + 0x254) && !(rivals && is_set(rivals + kIsThinking));
        if (!holds) lock.leave();
        return holds;
    }
};
} // namespace pc2::live
