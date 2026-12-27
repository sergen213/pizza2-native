#include "live_game.h"
#include <gtest/gtest.h>
#include <algorithm>
#include <cstring>
#include <fstream>
#include <mutex>
#include <unistd.h>
#include "game/internal.h"
#include "game/save_format.h"

using namespace pc2;
using namespace pc2::live;
namespace fs = std::filesystem;
namespace {
std::string read(const fs::path& p) { std::ifstream in(p, std::ios::binary); return {std::istreambuf_iterator<char>(in), {}}; }
void write(const fs::path& p, std::string_view data) { std::ofstream(p, std::ios::binary).write(data.data(), std::streamsize(data.size())); }
uint32_t u32(const std::string& s, size_t at) { uint32_t v; std::memcpy(&v, &s[at], 4); return v; }
std::string section(const std::string& save, int before, int entry) { return save.substr(u32(save, 0xf0 + size_t(before) * 4), u32(save, 0xf0 + size_t(entry) * 4) - u32(save, 0xf0 + size_t(before) * 4)); }

class LiveGame : public testing::Test {
protected:
    static inline Game* game; // outlives the test: guest threads keep running until the process ends
    fs::path dir;
    void SetUp() override {
        if (!std::getenv("PC2_GAME_DIR")) GTEST_SKIP() << "PC2_GAME_DIR is not set";
        dir = fs::temp_directory_path() / ("pc2-live-" + std::to_string(getpid()));
        fs::create_directories(dir);
        game = new Game;
        game->settings.speed_keys = true;
        game->settings.autosave_minutes = 28;
    }
    void TearDown() override { if (!dir.empty()) { std::error_code ec; fs::remove_all(dir, ec); } }
    void start() {
        ASSERT_TRUE(game->start(std::getenv("PC2_GAME_DIR"), dir)) << game->error;
        ASSERT_TRUE(game->new_game());
        game->pause(500);
    }
    fs::path save(const char* name) { auto p = resolve_nocase(dir, std::string("Save/Games/") + name); return p ? *p : fs::path{}; }
    fs::path quick_save() {
        const auto old = save("save_999.piz");
        const auto before = old.empty() ? fs::file_time_type{} : fs::last_write_time(old);
        game::request_quick_save();
        game->wait([&] { const auto p = save("save_999.piz"); return !p.empty() && fs::last_write_time(p) != before; }, 8000);
        return save("save_999.piz");
    }
};
} // namespace

TEST_F(LiveGame, SpeedScalesTheClockExactly) {
    ASSERT_NO_FATAL_FAILURE(start());
    EXPECT_EQ(ref<int>(0x57b9f0), 30); // autosave minutes: the nearest value the options page offers
    for (const double speed : {1.0, 8.0}) {
        game::set_speed(speed);
        const auto next = [&] { const auto s = game->steps(); game->wait([&] { return game->steps() != s; }, 5000); return clock::now(); };
        next();
        const auto from = next();
        const int steps = speed == 1 ? 2 : 16;
        for (int i = 0; i < steps; ++i) next();
        const double ratio = std::chrono::duration<double>(clock::now() - from).count() * speed / (steps * 3.125);
        EXPECT_NEAR(ratio, 1, 0.03) << speed << "x";
    }
}

// The new look asks for a town with every refresh of the screen.
TEST_F(LiveGame, AWindowThatAsksForTownsChangesNothingInTheGame) {
    using namespace guest;
    constexpr addr kStepGame = 0x481190;                    // every 200 ms of game time
    static addr step, draw;
    static std::atomic<int> steps, towns, chances;
    ASSERT_TRUE(game->start(std::getenv("PC2_GAME_DIR"), dir)) << game->error;
    step = hook(kStepGame, "count steps", [](Call& c) { ++steps; c.r.eax = call(step, {}); }, 0);
    draw = hook(game::function::kDrawMap, "count towns", [](Call& c) {
        ++towns;
        chances += game::decoration_chance();
        c.r.eax = thiscall(draw, c.r.ecx, {c.args[0]});
    }, 4);
    ASSERT_TRUE(game->new_game());
    game->pause(500);
    constexpr auto kRefresh = std::chrono::microseconds(6062);
    for (const double speed : {1.0, 8.0}) {
        SCOPED_TRACE(speed);
        game::set_speed(speed);
        const auto ask_for = [&](int refreshes) { for (auto next = clock::now(); refreshes--; std::this_thread::sleep_until(next += kRefresh)) game::ask_for_town(); };
        ask_for(50);
        steps = towns = chances = 0;
        const auto from = clock::now();
        constexpr int kRefreshes = 1000;
        ask_for(kRefreshes);
        const double seconds = std::chrono::duration<double>(clock::now() - from).count();
        EXPECT_NEAR(steps, 5 * speed * seconds, 1 + 0.02 * 5 * speed * seconds);
        EXPECT_GT(towns, 0.95 * kRefreshes);
        EXPECT_LE(towns, kRefreshes + 1);
        // 59 of 10,000 in 83 ms, as in the original.
        EXPECT_NEAR(chances, 59 * speed * seconds / 0.083, 0.02 * 59 * speed * seconds / 0.083);
        // Nobody asks any more: every 16 ms, as before.
        game->pause(300);
        towns = 0;
        game->pause(1000);
        EXPECT_NEAR(towns, 1000 / game::kUsualPeriodMs, 6);
    }
}

TEST_F(LiveGame, SpeedKeysDoNotFireWhileTyping) {
    ASSERT_NO_FATAL_FAILURE(start());
    win32::post_text("3");
    EXPECT_TRUE(game->wait([] { return game::speed() == 4; }, 1000));
    game->key("F5"); game->pause(1000);     // system view
    game->click(580, 297); game->pause(800); // save page
    game->click(692, 285); game->pause(800); // first slot: asks for a name
    win32::post_text("2"); game->pause(300);
    EXPECT_EQ(game::speed(), 4);
    game->click(745, 576);
    ASSERT_TRUE(game->wait([&] { return !save("save_000.piz").empty(); }, 5000));
    EXPECT_STREQ(read(save("save_000.piz")).c_str(), "2");
}

TEST_F(LiveGame, QuickLoadRestoresTheSavedGame) {
    ASSERT_NO_FATAL_FAILURE(start());
    const auto file = quick_save();
    ASSERT_FALSE(file.empty());
    std::string why;
    ASSERT_TRUE(game::check_save(file, why)) << why;
    const auto saved = read(file);
    const auto step = game->steps();
    game::set_speed(8); game->pause(3000); game::set_speed(1);
    ASSERT_GT(game->steps(), step + 3);
    game::request_quick_load();
    ASSERT_TRUE(game->wait([&] { return game->running() && game->view() == 1 && game->steps() <= step + 1; }, 10'000));
    const auto again = read(quick_save());
    EXPECT_EQ(section(saved, 4, 3), section(again, 4, 3)) << "players";
    EXPECT_EQ(section(saved, 3, 5), section(again, 3, 5)) << "companies";
    EXPECT_EQ(section(saved, 1, 2), section(again, 1, 2)) << "characters";
    EXPECT_TRUE(game::check_save(save("save_999.piz.bak"), why)) << "previous generation: " << why;
}

TEST_F(LiveGame, ADamagedSaveLeavesTheRunningGameAlone) {
    ASSERT_NO_FATAL_FAILURE(start());
    const auto file = quick_save();
    ASSERT_FALSE(file.empty());
    const auto data = read(file);
    write(file, std::string_view(data).substr(0, data.size() / 2));
    game::request_quick_load();
    game->pause(500);
    game::set_speed(8);
    const auto step = game->steps();
    EXPECT_TRUE(game->wait([&] { return game->running() && game->steps() > step; }, 3000));
    EXPECT_FALSE(guest::has_exited());
}

TEST_F(LiveGame, NoClickIsLostOrMovedInABurst) {
    ASSERT_NO_FATAL_FAILURE(start());
    static std::mutex mutex;
    static std::vector<std::pair<uint32_t, uint32_t>> seen; // message, x
    static guest::addr original;
    original = guest::hook(0x525fd0, "input", [](guest::Call& c) {
        if (c.args[0] == 0x201 || c.args[0] == 0x202) { std::lock_guard l(mutex); seen.emplace_back(c.args[0], c.args[2] & 0xffff); }
        c.r.eax = guest::thiscall(original, c.r.ecx, {c.args[0], c.args[1], c.args[2]});
    }, 12);
    std::vector<std::pair<uint32_t, uint32_t>> sent;
    for (int i = 0; i < 100; ++i) {
        const int x = 100 + i * 4;
        win32::post_mouse_move(x, 310);
        win32::post_mouse_button(win32::Button::Left, true, x, 310);
        win32::post_mouse_button(win32::Button::Left, false, x, 310);
        sent.emplace_back(0x201, x); sent.emplace_back(0x202, x);
    }
    game->wait([&] { std::lock_guard l(mutex); return seen.size() >= sent.size(); }, 3000);
    std::lock_guard l(mutex);
    EXPECT_EQ(seen, sent);
}

TEST_F(LiveGame, DraggingTheMapFollowsTheMouseExactly) {
    ASSERT_NO_FATAL_FAILURE(start());
    const auto camera = [&] { return ref<int32_t>(ref<uint32_t>(game->object() + 0x2fc) + 0x24); };
    int x = 300;
    win32::post_mouse_move(x, 300); game->pause(100);
    win32::post_mouse_button(win32::Button::Right, true, x, 300); game->pause(100);
    for (const int step : {1, -1}) { // past the left and right edge of the view, at 1000 Hz
        const int before = camera();
        for (int i = 0; i < 400; ++i) { win32::post_mouse_move(x += step, 300); game->pause(1); }
        game->pause(200);
        EXPECT_EQ(camera() - before, step * 400);
    }
    win32::post_mouse_button(win32::Button::Right, false, x, 300);
    game->pause(300);
    EXPECT_EQ(ref<uint32_t>(game->object() + 0x2d98), 0u) << "the drag did not end";
}

int main(int argc, char** argv) {
    testing::InitGoogleTest(&argc, argv);
    const int result = RUN_ALL_TESTS();
    std::fflush(nullptr);
    _exit(result); // guest threads are still running
}

// Films are decoded without the original library. The installation is the user's own, only without that file.
TEST_F(LiveGame, OpeningFilmsPlayWithoutBinkw32) {
    const fs::path original = std::getenv("PC2_GAME_DIR"), install = dir / "game";
    fs::create_directories(install);
    const auto library = resolve_nocase(original, "binkw32.dll");
    for (const auto& e : fs::directory_iterator(original)) if (!library || e.path() != *library) fs::create_symlink(e.path(), install / e.path().filename());
    ASSERT_FALSE(resolve_nocase(install, "binkw32.dll"));
    fs::create_directories(dir / "saves");
    game->opening_films = true;
    ASSERT_TRUE(game->start(install, dir / "saves")) << game->error;

    const auto window = [] { return ref<volatile uint32_t>(0x57df90); };
    app::Picture p;
    // How many different pictures there are, and how much of them is not black.
    const auto watch = [&](std::chrono::milliseconds time) {
        int pictures = 0;
        size_t most = 0;
        for (const auto end = clock::now() + time; clock::now() < end; game->pause(5)) {
            if (!game->host.frames.take(p)) continue;
            ++pictures;
            most = std::max(most, size_t(std::ranges::count_if(p.pixels, [](uint16_t v) { return v != 0; })));
        }
        return std::pair{pictures, most};
    };
    ASSERT_TRUE(game->wait([&] { return window() != 0; }, 20'000));
    const auto [pictures, lit] = watch(ms(5000));
    EXPECT_GT(pictures, 100) << "30 new pictures in a second";
    EXPECT_GT(lit, 100'000u) << "of 480,000";
    game->key("Escape");
    const auto from = clock::now();                             // the second film plays to its end: 251 pictures, 25 in a second
    const auto [more, bright] = watch(ms(3000));
    EXPECT_GT(more, 60);
    EXPECT_GT(bright, 100'000u);
    auto shown = clock::now();
    ASSERT_TRUE(game->wait([&] { if (window()) shown = clock::now(); return clock::now() - shown > ms(500); }, 25'000));
    EXPECT_NEAR(std::chrono::duration<double>(shown - from).count(), 10.0, 0.7);
    EXPECT_TRUE(game->to_menu());
}
