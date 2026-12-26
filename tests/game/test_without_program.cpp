// The whole game without fastfood2.exe: the program is not in the installation, only what the installer kept of it.
#include "user.h"
#include <gtest/gtest.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <unistd.h>
#include <vector>
#include "game/save_format.h"
#include "installer/installer.h"
#include "sim/branch_views.h"
#include "sim/city.h"
#include "sim/clock.h"
#include "sim/game.h"
#include "sim/game_start.h"
#include "sim/game_windows.h"
#include "sim/gui_menu.h"
#include "sim/gui_window.h"
#include "sim/lock.h"
#include "sim/person.h"
#include "sim/ad_campaign.h"
#include "sim/building.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/recipe.h"
#include "sim/score.h"
#include "sim/duties.h"
#include "sim/map.h"
#include "sim/placing.h"
#include "sim/program.h"
#include "sim/restaurant.h"
#include "sim/view_pages_town.h"
#include "sim/view_town_ports.h"
#include "sim/window_events.h"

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
        if (!guest::current_thread_id() || state.exchange(1)) return;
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
        if (!guest::current_thread_id() || state.exchange(1)) return;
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

// Two threads change figures of the same kind at the same time: the computer players hire while the people of the city walk.
TEST_F(WithoutProgram, NoChangeOfAFigureIsLost) {
    static sim::AnimationSet* set;
    static int32_t own;
    static std::atomic<bool> stop{false}, stopped{false};
    static const guest::addr grow = guest::make_thunk("test: other figures", [](guest::Call& c) {
        std::vector<int32_t> others;
        for (int i = 0; !stop; ++i) {
            sim::AnimationSet::Position ahead{};
            bool arrived;
            set->preview(own, 0, ahead, arrived);
            if (i % 20 == 0 && others.size() < 3000) others.push_back(set->add(-1));
        }
        for (const int32_t i : others) set->remove(i);
        stopped = true;
        c.r.eax = 0;
    }, 0);
    MainThread::install();
    int lost = 0;
    MainThread::run([&] {
        sim::Game& g = *running_game();
        const sim::Locked figures(g.figures_lock());
        set = g.people().at<Person>(0)->figure()->animations().get();
        own = set->add(-1);
        guest::create_thread(grow, 0, 0x10000, false, nullptr);
        for (int i = 1; i <= 300'000; ++i) {
            set->set_position(own, i, -i);
            int32_t x = 0, y = 0;
            set->position(own, x, y);
            lost += x != i || y != -i;
        }
        stop = true;
        while (!stopped) usleep(100);
        set->remove(own);
    });
    EXPECT_EQ(lost, 0);
    ASSERT_FALSE(guest::has_exited());
    quit();
}
// Where the original crashes: somebody who has got out of the part of the map that has cells takes a step.
TEST_F(WithoutProgram, SomebodyWalksOutsideOfTheMap) {
    MainThread::install();
    MainThread::run([] {
        sim::Game& g = *running_game();
        const sim::Locked figures(g.figures_lock());
        sim::Map& m = town();
        sim::Cell* hidden = nullptr;
        for (int32_t i = 0; i < m.cell_count() && !hidden; ++i) if (!m.cell(i)->state) hidden = m.cell(i);
        ASSERT_TRUE(hidden);
        for (int32_t i = 0; i < g.people().count; ++i) {
            Person* const p = g.people().at<Person>(i);
            if (!p || !p->figure() || p->map().get() != &m) continue;
            const sim::Point before = p->position(), at = m.middle(*hidden);
            sim::Figure& f = *p->figure();
            EXPECT_FALSE(m.way_is_blocked(f, at.x - m.feet_x(), at.y - m.feet_y()));
            m.enter_cells(f, at.x - m.feet_x(), at.y - m.feet_y());
            EXPECT_EQ(f.cell(), -1);
            EXPECT_EQ(p->position().x, before.x);
            return;
        }
        FAIL() << "nobody is in the town";
    });
    ASSERT_FALSE(guest::has_exited());
    quit();
}

// Found by sanitize.py: a click on a row of the recipes that is not there any more wrote behind the list.
TEST_F(WithoutProgram, AClickOnARecipeThatIsNotShown) {
    MainThread::install();
    MainThread::run([] {
        constexpr int32_t kFirstShown = 8001;
        const auto& s = sim::town_view_state().recipes;
        ASSERT_FALSE(s.all);
        sim::on_recipe_statistics_event(*running_game()->main_window(), kFirstShown, sim::gui::Note::Button, 1);
    });
    ASSERT_FALSE(guest::has_exited());
    quit();
}
// The computer players change the small map while the main thread goes through its elements.
TEST_F(WithoutProgram, ARemovedElementStaysReadable) {
    MainThread::install();
    MainThread::run([] {
        constexpr int32_t kId = 77'777;
        sim::gui::Window& w = *running_game()->main_window();
        sim::gui::Canvas* const removed = w.add_canvas(kId, 0, 0, 8, 8);
        ASSERT_TRUE(removed);
        const size_t bytes = guest::alloc_size(guest::to_guest(removed));
        w.remove(kId);
        std::vector<guest::addr> all;
        for (int i = 0; i < 1000; ++i) all.push_back(guest::alloc(bytes));
        EXPECT_EQ(std::ranges::count(all, guest::to_guest(removed)), 0);
        for (const guest::addr a : all) guest::free(a);
    });
    quit();
}

// Found by sanitize.py in long games.
TEST_F(WithoutProgram, ARivalStopsAdvertisingWhileNoRestaurantIsShown) {
    MainThread::install();
    MainThread::run([] {
        sim::Game& g = *running_game();
        const sim::Locked figures(g.figures_lock());
        auto& a = *guest::ptr<sim::AdCampaign>(guest::alloc(sim::AdCampaign::kBytes));
        std::memset(static_cast<void*>(&a), 0, sim::AdCampaign::kBytes);
        a.kind() = sim::AdCampaign::Kind::Restaurant;
        a.running() = 1;
        const auto shown = g.shown_restaurant();
        g.shown_restaurant() = nullptr;
        Person* boy = nullptr;                                  // he is asked for the restaurant that he works for
        for (int32_t i = 0; i < g.people().count && !boy; ++i) boy = g.person(i);
        ASSERT_TRUE(boy);
        const auto role = std::exchange(boy->role(), sim::Role::FlyerBoy);
        const auto doing = std::exchange(boy->state(), sim::State::Strolling);
        g.company(1)->stop_advertising(&a, false);
        boy->role() = role;
        boy->state() = doing;
        g.shown_restaurant() = shown;
        EXPECT_EQ(a.running(), 0);
    });
    ASSERT_FALSE(guest::has_exited());
    quit();
}
TEST_F(WithoutProgram, AdvertisingForARestaurantThatIsGivenUp) {
    const char* const saves = std::getenv("PC2_SAVE_DIR");
    if (!saves) GTEST_SKIP() << "PC2_SAVE_DIR is not set";
    ASSERT_NO_FATAL_FAILURE(load(fs::path(saves) / "third-quarter.piz"));
    MainThread::install();
    MainThread::run([] {
        sim::Game& g = *running_game();
        ASSERT_GT(g.company(1)->restaurants().count, 0);
        auto& a = *guest::ptr<sim::AdCampaign>(guest::alloc(sim::AdCampaign::kBytes));
        std::memset(static_cast<void*>(&a), 0, sim::AdCampaign::kBytes);
        a.kind() = sim::AdCampaign::Kind::Restaurant;
        a.restaurant() = g.company(1)->restaurants().count;
        const int32_t without_praise = a.rating_for(1, 0);
        a.praises() = sim::AdCampaign::Menu;
        EXPECT_EQ(a.rating_for(1, 0), without_praise);
    });
    ASSERT_FALSE(guest::has_exited());
    quit();
}
TEST_F(WithoutProgram, TheScoreOfManyRecipesReadsNoOtherMemory) {
    MainThread::install();
    MainThread::run([] {
        constexpr int32_t kRecipes = 60;
        sim::Company& c = *running_game()->company(1);
        auto* const memory = guest::ptr<std::byte>(guest::alloc(2 * sim::Recipe::kBytes));
        ASSERT_GT(c.recipes().count, 0);
        std::memcpy(memory, c.recipes().at<sim::Recipe>(0), sim::Recipe::kBytes);
        while (c.recipes().count < kRecipes) c.recipes().add(memory);
        int32_t rating[2];
        for (const int32_t behind : {0, 100}) {
            std::fill_n(reinterpret_cast<int32_t*>(memory + sim::Recipe::kBytes), sim::Recipe::kBytes / 4, behind);
            c.add_score();
            rating[behind != 0] = c.scores().at<sim::Score>(c.scores().count - 1)->recipes.rating;
        }
        EXPECT_EQ(rating[0], rating[1]);
    });
    quit();
}
TEST_F(WithoutProgram, FindingACellReadsNoOtherMemory) {
    MainThread::install();
    MainThread::run([] {
        sim::Game& g = *running_game();
        const sim::Locked figures(g.figures_lock());
        const sim::Locked drawing(g.drawing_lock());
        sim::Map& m = town();
        const size_t count = size_t(m.cell_count()), row = size_t(m.columns());
        const auto before = m.cells();
        auto* const memory = guest::ptr<sim::Cell>(guest::alloc((count + row) * sizeof(sim::Cell)));
        std::memset(static_cast<void*>(memory), 0, row * sizeof(sim::Cell));
        std::memcpy(static_cast<void*>(memory + row), before.get(), count * sizeof(sim::Cell));
        m.cells() = memory + row;
        const sim::Cell* found[2];
        for (const int32_t other : {0, 1'000'000}) {
            for (size_t i = 0; i < row; ++i) memory[i].x = other;
            found[other != 0] = m.cell_at(1, m.cell_height() - (m.cell_height() >> 1), sim::Map::From::Map);
        }
        EXPECT_EQ(found[0], found[1]);
        m.cells() = before;
    });
    ASSERT_FALSE(guest::has_exited());
    quit();
}
TEST_F(WithoutProgram, NoWayLeadsToTheHousesWithATelephone) {
    const char* const saves = std::getenv("PC2_SAVE_DIR");
    if (!saves) GTEST_SKIP() << "PC2_SAVE_DIR is not set";
    ASSERT_NO_FATAL_FAILURE(load(fs::path(saves) / "third-quarter.piz"));
    MainThread::install();
    MainThread::run([] {
        sim::Game& g = *running_game();
        const sim::Locked figures(g.figures_lock());
        for (int32_t i = 0; i < g.people().count; ++i) {
            Person* const p = g.person(i);
            if (!p || !p->is(sim::Role::ErrandBoy) || !p->inside() || !p->pizzeria() || !p->building() || !g.restaurant_in(*p->pizzeria())) continue;
            p->map() = g.restaurant_in(*p->pizzeria())->map();
            p->building() = p->pizzeria();
            p->off_duty() = 0;
            p->sent_away() = 0;
            g.restaurant_in(*p->pizzeria())->deliveries().clear();
            g.staff().at<sim::Employee>(p->employee())->duty() = sim::Duty::AnswerPhone;
            sim::List& houses = *g.cities().at<sim::City>(p->city())->phoning_buildings();
            ASSERT_GT(houses.count, 0);
            Person* hungry = nullptr;
            for (int32_t k = 0; k < g.people().count && !hungry; ++k) if (Person* const other = g.person(k); other && other->is_guest()) hungry = other;
            ASSERT_TRUE(hungry);
            hungry->set_state(sim::State::WaitingForCourier);
            hungry->expected_rating() = 0;
            for (int32_t k = 0; k < houses.count; ++k) houses.at<sim::Building>(k)->visitors().add(uint32_t(hungry->id()));
            const auto accepted = [&] {
                p->halt();
                p->set_state(sim::State::Working);
                p->set_job(sim::Job::None);
                p->orders().clear();
                sim::step_inside(*p);
                return p->orders().count;
            };
            EXPECT_EQ(accepted(), 1);
            const int32_t door = p->building()->door();
            for (int32_t k = 0; k < houses.count; ++k) houses.at<sim::Building>(k)->door() = -1;
            p->building()->door() = door;
            EXPECT_EQ(accepted(), 0);
            hungry->set_state(sim::State::Strolling);
            return;
        }
        FAIL() << "no errand boy is at work";
    });
    ASSERT_FALSE(guest::has_exited());
    quit();
}

TEST_F(WithoutProgram, ThePageOfARestaurantThatIsGivenUp) {
    MainThread::install();
    MainThread::run([] {
        constexpr int32_t kBranchAfter = 8005;
        sim::Game& g = *running_game();
        const auto shown = g.shown_building();
        sim::Building* free = nullptr;
        for (int32_t i = 0; i < g.played_city().buildings().count && !free; ++i)
            if (auto* const b = g.played_city().buildings().at<sim::Building>(i); !g.company_or_none(b->company())) free = b;
        ASSERT_TRUE(free);
        g.shown_building() = free;
        sim::on_branch_event(*g.main_window(), kBranchAfter, sim::gui::Note::Button, 0);
        g.shown_building() = shown;
    });
    ASSERT_FALSE(guest::has_exited());
    quit();
}
TEST_F(WithoutProgram, SomebodyLooksForWorkInATownWithoutAdministration) {
    MainThread::install();
    MainThread::run([] {
        sim::Game& g = *running_game();
        const sim::Locked figures(g.figures_lock());
        std::vector<sim::Building*> closed;
        for (int32_t i = 0; i < g.played_city().buildings().count; ++i)
            if (auto* const b = g.played_city().buildings().at<sim::Building>(i); b->type() == sim::BuildingType::Administration) closed.push_back(b);
        for (sim::Building* const b : closed) b->type() = sim::BuildingType::Ruin;
        Person& p = sim::new_person(sim::Role::JobSeeker, g.current_city());
        for (sim::Building* const b : closed) b->type() = sim::BuildingType::Administration;
        ASSERT_TRUE(p.home());
        EXPECT_EQ(p.home()->type(), sim::BuildingType::Residence);
        p.remove_figure();
    });
    ASSERT_FALSE(guest::has_exited());
    quit();
}
TEST_F(WithoutProgram, APageAboutNothing) {
    MainThread::install();
    MainThread::run([] {
        sim::Game& g = *running_game();
        const int32_t before = g.page_state();
        for (const int32_t subject : {0, 27, 33}) EXPECT_FALSE(sim::program().menu->find(int32_t(sim::open_subject(g, sim::Subject(subject))))) << subject;
        g.page_state() = before;
    });
    ASSERT_FALSE(guest::has_exited());
    quit();
}
TEST_F(WithoutProgram, AHouseToRentInAnEarlierGame) {
    MainThread::install();
    MainThread::run([] {
        sim::Game& g = *running_game();
        auto& state = sim::town_view_state().rent;
        auto* const old = guest::ptr<sim::Building>(guest::alloc(sim::Building::kBytes));
        std::memset(static_cast<void*>(old), 0, sim::Building::kBytes);
        old->city() = 99;
        std::vector<std::pair<sim::Building*, sim::BuildingType>> rented;
        for (int32_t i = 0; i < g.played_city().buildings().count; ++i)
            if (auto* const b = g.played_city().buildings().at<sim::Building>(i); b->type() >= sim::BuildingType::EmptyRestaurant && b->type() <= sim::BuildingType::EmptyWarehouse3)
                rented.emplace_back(b, std::exchange(b->type(), sim::BuildingType::Residence));
        const auto shown = g.shown_building();
        g.shown_building() = nullptr;
        state.building = old;
        sim::fill_rent_building(*g.main_window(), false);
        EXPECT_FALSE(state.building);
        EXPECT_FALSE(g.shown_building());
        sim::end_rent_building();
        g.shown_building() = shown;
        for (const auto& [b, type] : rented) b->type() = type;
    });
    ASSERT_FALSE(guest::has_exited());
    quit();
}
TEST_F(WithoutProgram, TheWaysOfAChangedRoomStayReadable) {
    const char* const saves = std::getenv("PC2_SAVE_DIR");
    if (!saves) GTEST_SKIP() << "PC2_SAVE_DIR is not set";
    ASSERT_NO_FATAL_FAILURE(load(fs::path(saves) / "third-quarter.piz"));
    MainThread::install();
    MainThread::run([] {
        sim::Game& g = *running_game();
        const sim::Locked figures(g.figures_lock());
        ASSERT_GT(g.company(1)->restaurants().count, 0);
        sim::Map& room = *g.company(1)->restaurants().at<Restaurant>(0)->map();
        const guest::addr old = sim::address_of(room.footpaths().get());
        const size_t bytes = guest::alloc_size(old);
        room.build_footpaths();
        std::vector<guest::addr> all;
        for (int i = 0; i < 100; ++i) all.push_back(guest::alloc(bytes));
        EXPECT_EQ(std::ranges::count(all, old), 0);
        EXPECT_NE(sim::address_of(room.footpaths().get()), old);
        for (const guest::addr a : all) guest::free(a);
    });
    quit();
}

int main(int argc, char** argv) {
    testing::InitGoogleTest(&argc, argv);
    const int result = RUN_ALL_TESTS();
    std::fflush(nullptr);
    _exit(result);
}
