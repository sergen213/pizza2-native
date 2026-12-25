// The whole game without fastfood2.exe: the program is not in the installation, only what the installer kept of it.
#include "user.h"
#include <gtest/gtest.h>
#include <algorithm>
#include <unistd.h>
#include <vector>
#include "game/save_format.h"
#include "installer/installer.h"
#include "sim/clock.h"
#include "sim/map.h"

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
sim::Map& town() { return *running_game()->played_city().map(); }
void change_view(int32_t view) { guest::thiscall(0x4850a0, sim::address_of(running_game()), {uint32_t(view), 0}); }
bool shows(int32_t view) {
    return User::wait([&] { sim::Game* const g = running_game(); return g->view() == view && !g->next_view(); }, 500);
}
} // namespace

// Found by long_play: the view was beside the map afterwards, and the picture of the town crashed.
TEST_F(WithoutProgram, LeavingTheTownBeforeItsNewHeightIsShown) {
    constexpr int32_t kFar = 2, kNear = 0;
    MainThread::install();
    for (const int32_t other : {sim::Game::PizzaView, sim::Game::RestaurantView, sim::Game::StatisticsView}) {
        if (other == sim::Game::RestaurantView && !MainThread::get([] { return running_game()->company(1)->restaurants().count; })) continue;
        SCOPED_TRACE(other);
        MainThread::run([] { guest::thiscall(0x485a80, sim::address_of(running_game()), {uint32_t(kNear)}); });
        game::set_redraw_period(16);
        game->pause(1000);                                      // some pictures
        game::set_redraw_period(1000);                          // so none comes between the two
        game->pause(100);
        MainThread::run([&] {
            sim::Game& g = *running_game();
            constexpr uint32_t kCorner = 100'000;
            guest::thiscall(0x48b8a0, sim::address_of(&g), {sim::address_of(&town()), kCorner, kCorner});
            guest::thiscall(0x485a80, sim::address_of(&g), {uint32_t(kFar)});
            if (other == sim::Game::RestaurantView) g.shown_restaurant() = g.company(1)->restaurants().at<Restaurant>(0);
            change_view(other);
        });
        ASSERT_TRUE(shows(other));
        MainThread::run([] { change_view(sim::Game::CityView); });
        ASSERT_TRUE(shows(sim::Game::CityView));
        game->pause(1500);
        ASSERT_FALSE(guest::has_exited());
        MainThread::run([] {
            sim::Map& m = town();
            EXPECT_LE(m.view_x(), m.view_max_x());
            EXPECT_LE(m.view_y(), m.view_max_y() + m.view_margin_bottom());
        });
    }
    quit();
}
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

int main(int argc, char** argv) {
    testing::InitGoogleTest(&argc, argv);
    const int result = RUN_ALL_TESTS();
    std::fflush(nullptr);
    _exit(result);
}
