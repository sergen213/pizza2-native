// The whole game without fastfood2.exe: the program is not in the installation, only what the installer kept of it.
#include "live_game.h"
#include <gtest/gtest.h>
#include <algorithm>
#include <atomic>
#include <unistd.h>
#include <vector>
#include "game/save_format.h"
#include "installer/installer.h"
#include "sim/city.h"
#include "sim/game.h"
#include "sim/game_start.h"
#include "sim/branch_views.h"
#include "sim/gui_window.h"
#include "sim/restaurant.h"
#include "sim/map.h"
#include "sim/placing.h"
#include "sim/lock.h"
#include "sim/gui_menu.h"
#include "sim/program.h"

using namespace pc2;
using namespace pc2::live;
namespace fs = std::filesystem;
namespace {
class WithoutProgram : public testing::Test {
protected:
    static inline Game* game; // outlives the test: threads of the game run until the process ends
    fs::path dir;
    void SetUp() override {
        const char* const original = std::getenv("PC2_GAME_DIR");
        if (!original) GTEST_SKIP() << "PC2_GAME_DIR is not set";
        dir = fs::temp_directory_path() / ("pc2-without-program-" + std::to_string(getpid()));
        fs::create_directories(dir / "game");
        Paths paths;
        paths.data = dir;
        ASSERT_TRUE(installer::program_content(paths, original));
        const auto program = resolve_nocase(original, "fastfood2.exe");
        for (const auto& e : fs::directory_iterator(original)) if (!program || e.path() != *program) fs::create_symlink(e.path(), dir / "game" / e.path().filename());
        ASSERT_FALSE(resolve_nocase(dir / "game", "fastfood2.exe"));
        game = new Game;
        game->without_program = true;
        ASSERT_TRUE(game->start(dir / "game", dir)) << game->error;
        ASSERT_TRUE(game->new_game()) << guest::missing_function();
        game->pause(500);
    }
    void TearDown() override { if (!dir.empty()) { std::error_code ec; fs::remove_all(dir, ec); } }

    fs::path quick_file() { return dir / "Save" / "Games" / "save_999.piz"; }
    void save() {
        std::error_code ec;
        fs::remove(quick_file(), ec);
        game::request_quick_save();
        ASSERT_TRUE(game->wait([&] { return fs::exists(quick_file()); }, 10'000)) << guest::missing_function();
        std::string why;
        EXPECT_TRUE(game::check_save(quick_file(), why)) << why;
    }
    void load(const fs::path& file) {
        fs::create_directories(quick_file().parent_path());
        fs::copy_file(file, quick_file(), fs::copy_options::overwrite_existing);
        constexpr uint16_t kNoYear = 60'000;                    // only the loaded game has another one
        const auto year = [] () -> uint16_t& { return ref<uint16_t>(ref<uint32_t>(game->object() + 0x94) + 4); };
        year() = kNoYear;
        game::request_quick_load();
        ASSERT_TRUE(game->wait([&] { return game->running() && game->view() == 1 && year() != kNoYear; }, 20'000)) << guest::missing_function();
    }
    // Five-minute steps at eight times the speed.
    void play(int64_t steps) {
        const int64_t end = game->steps() + steps;
        game::set_speed(8);
        EXPECT_TRUE(game->wait([&] { return game->running() && game->steps() >= end; }, int(steps * 3125 / 8 * 2) + 5000)) << guest::missing_function();
        game::set_speed(1);
    }
    void quit() {
        win32::post_close();
        ASSERT_TRUE(game->wait([] { return guest::has_exited(); }, 10'000));
        uint32_t code = 1;
        guest::has_exited(&code);
        EXPECT_EQ(code, 0u) << guest::missing_function();
    }
};
} // namespace

TEST_F(WithoutProgram, ANewGameUntilTheNextDay) {
    constexpr int kStepsOfADay = 288;
    play(kStepsOfADay + 3);
    ASSERT_NO_FATAL_FAILURE(save());
    quit();
}
TEST_F(WithoutProgram, EverySavedGame) {
    const char* const saves = std::getenv("PC2_SAVE_DIR");
    if (!saves) GTEST_SKIP() << "PC2_SAVE_DIR is not set";
    std::vector<fs::path> files;
    for (const auto& e : fs::directory_iterator(saves)) if (e.path().extension() == ".piz") files.push_back(e.path());
    std::ranges::sort(files);
    ASSERT_FALSE(files.empty());
    for (const fs::path& file : files) {
        SCOPED_TRACE(file.filename().string());
        ASSERT_NO_FATAL_FAILURE(load(file));
        play(13);                                               // over the end of an hour
        ASSERT_NO_FATAL_FAILURE(save());
        ASSERT_FALSE(guest::has_exited()) << guest::missing_function();
    }
    quit();
}

// The clock can end an hour when the old game is already deleted and the new one not yet complete.
TEST_F(WithoutProgram, HoursThatEndDuringLoadingDoNotCount) {
    const char* const saves = std::getenv("PC2_SAVE_DIR");
    if (!saves) GTEST_SKIP() << "PC2_SAVE_DIR is not set";
    uint32_t hours[2];
    for (const bool end : {false, true}) {
        if (end) game->host.on_picture = [] {
            const sim::ProgramState& p = sim::program();
            if (p.menu->modal && p.menu->modal == p.loading_window) p.menu->tell_game(sim::gui::Note(sim::GameNote::HourPassed), 0);
        };
        ASSERT_NO_FATAL_FAILURE(load(fs::path(saves) / "one-restaurant.piz"));
        hours[end] = sim::game().clock().total_hours;
    }
    EXPECT_LE(hours[1] - hours[0], 1u);                         // the last one may come when everything is complete
    ASSERT_FALSE(guest::has_exited()) << guest::missing_function();
    quit();
}
// Where the original crashes, because two threads are at work or the mouse moves while a view is closed.
TEST_F(WithoutProgram, NothingWhereSomethingIsExpected) {
    static std::atomic<int> state{0};
    game->host.on_picture = [] {
        if (!guest::on_guest_thread() || state.exchange(1)) return;
        sim::Game& g = sim::game();
        {
            const sim::Locked figures(g.figures_lock());
            const auto map = g.shown_map();
            const int32_t type = std::exchange(g.placed_type(), 0);
            g.shown_map() = nullptr;
            EXPECT_FALSE(sim::can_stand(g, {100, 100, false}, true));
            g.shown_map() = map;
            g.placed_type() = type;
        }
        int32_t column = -1, row = -1;
        sim::Map& m = *g.played_city().map();
        m.right_corner({200'000, 200'000, 200'100, 200'100}, column, row);      // of a view that lies beside the map
        EXPECT_TRUE(m.cell(column, row));
        {
            const sim::Locked figures(g.figures_lock());
            const auto restaurant = g.shown_restaurant();
            g.shown_restaurant() = nullptr;
            sim::fill_branch_staff(*g.main_window(), false, false);
            g.shown_restaurant() = restaurant;
        }
        constexpr uint32_t kNoFunction = 0x401001, kClosedWindow = 0x10;
        sim::program().menu->post(kNoFunction, kClosedWindow, 1, sim::gui::Note::Button, 0);
        state = 2;
    };
    ASSERT_TRUE(game->wait([] { return state == 2; }, 10'000));
    game->pause(500);
    ASSERT_FALSE(guest::has_exited()) << guest::missing_function();
    quit();
}

// The news that a window goes away can make its handler close it as well.
TEST_F(WithoutProgram, AWindowThatClosesItselfWhileItIsClosedIsDeletedOnce) {
    static std::atomic<int> state{0};
    static std::atomic<int> before, after;
    static const guest::addr handler = guest::make_thunk("test: handler", [](guest::Call& c) {
        if (sim::gui::Note(c.args[2]) == sim::gui::Note::WindowHide) sim::program().menu->close(guest::ptr<sim::gui::Window>(c.args[0]));
    }, 0);
    game->host.on_picture = [] {
        if (!guest::on_guest_thread() || state.exchange(1)) return;
        sim::gui::MenuSystem& m = *sim::program().menu;
        before = m.count;
        const uint32_t number = m.open(sim::Rect{10, 10, 50, 50}, handler);
        m.show(int32_t(number));
        m.close(m.find(int32_t(number)));
        after = m.count;
        state = 2;
    };
    ASSERT_TRUE(game->wait([] { return state == 2; }, 10'000));
    EXPECT_EQ(before, after);
    ASSERT_FALSE(guest::has_exited()) << guest::missing_function();
    quit();
}

int main(int argc, char** argv) {
    testing::InitGoogleTest(&argc, argv);
    const int result = RUN_ALL_TESTS();
    std::fflush(nullptr);
    _exit(result);
}
