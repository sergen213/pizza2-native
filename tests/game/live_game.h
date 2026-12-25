#pragma once
// Runs the user's own game inside the test process, without a window or sound. One session per process.
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <string>
#include <thread>
#include "app/keys.h"
#include "app/script.h"
#include "app/session.h"
#include "game/game.h"
#include "game/internal.h"
#include "runtime/guest.h"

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
    bool native_code = true;
    bool without_program = std::getenv("PC2_WITHOUT_PROGRAM");      // fastfood2.exe stays out of memory
    bool opening_films = false;

    bool start(const std::filesystem::path& game_dir, const std::filesystem::path& saves) {
        setenv("SDL_AUDIO_DRIVER", "dummy", 1);
        app::SessionOptions o;
        settings.game_dir = game_dir;
        settings.skip_intro = !opening_films;
        save_dir = o.save_dir = o.paths.config = o.paths.data = saves;
        o.settings = settings;
        o.native_code = native_code;
        o.without_program = without_program;
        return app::start_game(o, host, error);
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
    static uint32_t view() { return object() ? ref<uint32_t>(object() + game::kView) : 0; }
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
} // namespace pc2::live
