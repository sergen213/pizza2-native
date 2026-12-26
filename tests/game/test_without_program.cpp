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
#include "sim/recipe.h"
#include "sim/restaurant.h"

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
// Found by long_play: a picture of the room from the height of the town crashed.
TEST_F(WithoutProgram, EnteringRestaurantsFromAbove) {
    const char* const saves = std::getenv("PC2_SAVE_DIR");
    if (!saves) GTEST_SKIP() << "PC2_SAVE_DIR is not set";
    ASSERT_NO_FATAL_FAILURE(load(fs::path(saves) / "third-quarter.piz"));
    constexpr uint32_t kFar = 2;
    MainThread::install();
    game::set_redraw_period(1);                                 // so that one comes in the worst moment
    User user(1);
    for (int i = 0; i < 100 && !guest::has_exited(); ++i) {
        MainThread::run([] { guest::thiscall(0x485a80, sim::address_of(running_game()), {kFar}); });
        game->pause(30);
        const auto [company, restaurant] = MainThread::get([&] {
            std::vector<std::pair<int32_t, int32_t>> all;
            for (int32_t c = 0; c < sim::kCompanies; ++c) if (Company* const owner = running_game()->company(c).get()) for (int32_t r = 0; r < owner->restaurants().count; ++r) all.emplace_back(c, r);
            return all[size_t(i) % std::min(all.size(), size_t(3))];
        });
        ASSERT_TRUE(user.enter(company, restaurant));
        MainThread::run([] {                                    // the user looks into the last corner, where the view is also next time
            constexpr uint32_t kCorner = 100'000;
            guest::thiscall(0x48b8a0, sim::address_of(running_game()), {sim::address_of(running_game()->shown_map().get()), kCorner, kCorner});
        });
        game->pause(20);
        ASSERT_TRUE(user.go(sim::Game::CityView));
    }
    ASSERT_FALSE(guest::has_exited());
    quit();
}
// Found by long_play: the page about him was filled with the plan of a restaurant that the user does not have.
TEST_F(WithoutProgram, DismissingSomebodyAfterAVisitToARival) {
    const char* const saves = std::getenv("PC2_SAVE_DIR");
    if (!saves) GTEST_SKIP() << "PC2_SAVE_DIR is not set";
    ASSERT_NO_FATAL_FAILURE(load(fs::path(saves) / "third-quarter.piz"));
    MainThread::install();
    User user(1);
    enum { kDismiss = 1151 };
    Restaurant* const own = MainThread::get([] { return running_game()->company(0)->restaurants().at<Restaurant>(0); });
    const auto workers = [&] { return MainThread::get([&] { return own->staff().count; }); };
    const int before = workers();
    ASSERT_GT(before, 0);
    MainThread::run([&] {
        sim::Game& g = *running_game();
        Restaurant* const rival = g.company(1)->restaurants().at<Restaurant>(0);
        ASSERT_TRUE(rival);
        while (g.company(0)->restaurants().find(rival->number())) ++rival->number();     // one that the user has no restaurant for
        g.shown_restaurant() = rival;
        Person& p = *own->staff().at<sim::Shift>(0)->employee->person();
        g.shown_person() = nullptr;
        guest::thiscall(0x483fd0, sim::address_of(&g), {0, sim::address_of(&p), 0, 1});  // a click on him in the street
    });
    ASSERT_TRUE(user.press_in_page(kDismiss));
    user.answer(true);
    ASSERT_FALSE(guest::has_exited());
    EXPECT_EQ(workers(), before - 1);
    quit();
}
// Found by long_play: a click on somebody who took part in an older contest, or who has just left this one, crashed.
TEST_F(WithoutProgram, EntrantsOfAnOlderContest) {
    enum { kTaskTab = 1027, kFirstEntrant = 8001, kSecondEntrant = 1026 };
    MainThread::install();
    User user(1);
    const auto take_part = [](int32_t companies) {
        MainThread::run([=] {
            sim::Game& g = *running_game();
            g.played_city().contest_hours() = 24;
            for (int32_t i = 0; i < sim::kCompanies; ++i) if (Company* const c = g.company(i).get()) {
                c->contest_entry() = i < companies ? 0 : -1;
                if (c->contest_recipe()) continue;
                const guest::addr recipe = guest::call(0x54e221, {sim::Recipe::kBytes});
                guest::thiscall(0x50fc20, recipe, {0, 0});
                c->contest_recipe() = guest::ptr<sim::Recipe>(recipe);
            }
        });
    };
    const auto open_task = [&] { return user.go(sim::Game::CityView) && user.go(sim::Game::PizzaView) && user.open_tab(kTaskTab); };
    take_part(2);
    ASSERT_TRUE(open_task());
    EXPECT_TRUE(user.press_in_page(kSecondEntrant));
    EXPECT_TRUE(user.press_in_page(kFirstEntrant));             // the button that is down cannot be pressed again
    take_part(1);                                               // he leaves while the page is open
    EXPECT_TRUE(user.press_in_page(kSecondEntrant));
    ASSERT_FALSE(guest::has_exited());
    ASSERT_TRUE(open_task());                                   // and is not there any more when it is opened again
    EXPECT_FALSE(user.press_in_page(kSecondEntrant));
    ASSERT_FALSE(guest::has_exited());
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
