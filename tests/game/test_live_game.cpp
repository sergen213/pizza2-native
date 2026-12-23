#include "live_game.h"
#include <gtest/gtest.h>
#include <cstring>
#include <fstream>
#include <mutex>
#include <unistd.h>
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
    }, 12, 5);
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
