// Real games against a server that plays by simple rules (tests/llm/fake_server.h): prompt, answer, moves, results, next prompt.
#include "patient_mind.h"
#include "user.h"
#include <gtest/gtest.h>
#include <fstream>
#include <map>
#include <unistd.h>
#include "../llm/fake_server.h"
#include "sim/items.h"
#include "sim/rival_mind_state.h"

using namespace pc2;
using namespace pc2::live;
using namespace std::chrono_literals;
namespace fs = std::filesystem;
namespace {
using llm::test::FakeServer, llm::test::Request, llm::test::Response;
using sim::Move, sim::MoveResult;

class LlmGame : public testing::Test {
protected:
    static inline Game* game;                       // these outlive the test: threads of the game run until the process ends
    static inline Patient* mind;
    static inline std::atomic<int> remarks{0};
    static constexpr int kRivals = 3;
    fs::path dir;

    void SetUp() override {
        const char* const original = std::getenv("PC2_GAME_DIR");
        if (!original) GTEST_SKIP() << "PC2_GAME_DIR is not set";
        dir = fs::temp_directory_path() / ("pc2-llm-game-" + std::to_string(getpid()));
        fs::create_directories(dir);
        game = new Game;
        ASSERT_TRUE(game->start(original, dir)) << game->error;
        static guest::addr sleep;                   // where a thread looks again and again whether another one is ready, time cannot jump
        sleep = std::exchange(ref<guest::addr>(0x55c08c), guest::stdcall_thunk<+[](uint32_t ms) { guest::call(sleep, {game::time_jumps() ? std::min(ms, 1u) : ms}); }>("Sleep"));
    }
    void TearDown() override { if (!dir.empty()) { std::error_code ec; fs::remove_all(dir, ec); } }
    static llm::Config config(const std::string& address) {
        llm::Config c;
        c.address = llm::full_address(address);
        c.model = "small-model";
        c.timeout = 10s; c.pause = 0ms; c.glance = 0ms; c.rest = 100ms; c.longest_rest = 100ms;
        if (const char* file = std::getenv("PC2_LLM_LOG")) c.log = file;
        return c;
    }
    // Berlin with headquarters, so that every kind of move can be made soon.
    void begin(const llm::Config& c) {
        mind = new Patient(c, [](const std::string&, const std::string&) { ++remarks; });
        sim::set_rival_mind(mind);
        ASSERT_TRUE(game->to_menu());
        MainThread::install();
        MainThread::run([] {
            sim::GameSettings& s = settings_of_game();
            std::strcpy(s.companies[0].player_name, "Tester");
            std::strcpy(s.companies[0].company_name, "User's Pizza");
            s.companies[0].money = 100; s.companies[0].takes_part = 1;
            s.difficulty = 3; s.population = 250; s.has_missions = 0; s.play_time = 11;
            std::ranges::fill(s.goals, -1);
            s.free_game = 1; s.mission = 0;
            std::strcpy(s.city, "ber");
            s.start_headquarters = 3; s.has_start_headquarters = 1; s.most_headquarters = 6; s.has_most_headquarters = 1; s.rivals_have_restaurants = 1;
            for (int i = 1; i < sim::GameSettings::kCompanies; ++i) s.companies[i].takes_part = i <= kRivals;
            next_menu_page() = sim::MenuPage::Play;
        });
        ASSERT_TRUE(Game::wait([] { return Game::running() && Game::view() == 1; }, 120'000));
        ASSERT_TRUE(Game::wait([] { return mind->forgets > 0; }, 60'000));
    }
    static uint32_t hour() { return sim::game().clock().total_hours; }
    static void play(uint32_t hours) {
        const uint32_t end = hour() + hours;
        game::set_redraw_period(1000);
        game::let_time_jump(true);
        EXPECT_TRUE(Game::wait([&] { return hour() >= end; }, 240'000));
        game::let_time_jump(false);
        game::set_redraw_period(16);
    }
    static std::map<int32_t, int32_t> prices(int32_t player) {
        const std::lock_guard l(sim::mind_lock());
        std::map<int32_t, int32_t> out;
        for (const auto& [n, p] : sim::mind_memory(player).prices) out[n] = p.percent;
        return out;
    }
    static int32_t restaurants(int32_t player) { return sim::game().rivals()->rival(player).company()->restaurants().count; }
    fs::path quick_file() { return dir / "Save" / "Games" / "save_999.piz"; }
    void save() {
        std::error_code ec;
        fs::remove(quick_file(), ec);
        game::request_quick_save();
        ASSERT_TRUE(Game::wait([&] { return fs::exists(quick_file()); }, 60'000));
    }
    void load() {
        const auto year = []() -> uint16_t& { return sim::game().clock().year; };
        const int before = mind->forgets;
        MainThread::run([&] { year() = 60'000; });  // only the loaded game has another one
        game::request_quick_load();
        ASSERT_TRUE(Game::wait([&] { return Game::running() && Game::view() == 1 && year() != 60'000 && mind->forgets > before && mind->settled; }, 60'000));
    }
    static void quit() {
        win32::post_close();
        ASSERT_TRUE(Game::wait([] { return guest::has_exited(); }, 20'000));
        uint32_t code = 1;
        guest::has_exited(&code);
        EXPECT_EQ(code, 0u) << guest::missing_function();
        const auto t = live::clock::now();
        mind->mind.stop();
        EXPECT_LT(live::clock::now() - t, 1s);
    }
    static std::string question(const Request& r) { return llm::test::all_questions(nlohmann::json::parse(r.body)); }
};
} // namespace

TEST_F(LlmGame, ThreeCompaniesForMoreThanADay) {
    static FakeServer server(llm::test::player);
    auto c = config(server.address());
    ASSERT_NO_FATAL_FAILURE(begin(c));
    std::map<int32_t, int32_t> before;
    ASSERT_TRUE(mind->run([&] { for (int p = 1; p <= kRivals; ++p) before[p] = restaurants(p); }));
    const auto began = live::clock::now();
    constexpr int kHours = 30;
    play(kHours);
    std::cout << kHours << " hours in " << std::chrono::duration<double>(live::clock::now() - began).count() << " s, " << server.count() << " requests\n";
    ASSERT_TRUE(mind->run([&] {
        int opened = 0;
        for (int p = 1; p <= kRivals; ++p) opened += restaurants(p) - before[p];
        EXPECT_GE(opened, kRivals);
        for (int p = 1; p <= kRivals; ++p) EXPECT_FALSE(prices(p).empty()) << p;
    }));
    for (const auto kind : {Move::Kind::OpenRestaurant, Move::Kind::SetPrices, Move::Kind::Advertise}) EXPECT_GE(mind->count(kind), kRivals) << int(kind);
    EXPECT_GE(mind->count(Move::Kind::Sabotage) + mind->count(Move::Kind::Sabotage, MoveResult::Kind::Failed), 1);
    EXPECT_GE(remarks, kRivals);

    // Never more than twelve a day for each, and nearly all of them.
    const auto requests = server.requests();
    EXPECT_LE(requests.size(), size_t(kRivals * 12 * 2) + 1);
    EXPECT_GE(requests.size(), size_t(kRivals * 8));
    int with_results = 0;
    size_t longest = 0, longest_talk = 0;
    for (const Request& r : requests) {
        const std::string q = question(r);
        const auto messages = nlohmann::json::parse(r.body)["messages"];
        with_results += std::ranges::any_of(messages, [](const auto& m) { return m["role"] == "tool" && m["content"].template get<std::string>().starts_with("done, restaurant "); });
        longest_talk = std::max(longest_talk, messages.size());
        longest = std::max(longest, r.body.size());
        EXPECT_FALSE(q.contains("could not be used")) << q;
    }
    EXPECT_GE(with_results, kRivals);
    EXPECT_GT(longest_talk, 10u);               // one conversation until the context is full
    EXPECT_LT(longest * 2 / 7, 8192u);          // the server does not say how much it can read
    std::cout << "longest request " << longest << " bytes\n";
    EXPECT_FALSE(guest::has_exited());
    quit();
}

// Saving, loading, a company's end and the end of the program while the model thinks.
TEST_F(LlmGame, EverythingCanHappenDuringARequest) {
    static std::atomic<bool> silent{false};
    static std::atomic<int> unanswered{0};
    static FakeServer server([](const Request& r) { Response a = llm::test::player(r); if (silent) { a.end = Response::End::Silence; ++unanswered; } return a; });
    server.models = R"({"data":[{"id":"small-model","context_length":100000}]})"; // no conversation gets full
    auto c = config(server.address());
    c.requests_a_day = 0;
    c.timeout = 300s;                               // on a slow computer as well
    ASSERT_NO_FATAL_FAILURE(begin(c));
    play(4);
    const auto thinks = [&] {
        const int before = unanswered;
        silent = true; mind->waits = false;
        game::set_speed(8);
        ASSERT_TRUE(Game::wait([&] { return unanswered > before && mind->mind.status().thinking; }, 60'000));
        game::set_speed(1);
    };
    ASSERT_NO_FATAL_FAILURE(thinks());
    const auto moves_left = [] { for (int p = 1; p <= kRivals; ++p) if (mind->mind.state(p) == sim::RivalMind::State::HasMove) return true; return mind->open_moves > 0; };
    game::set_speed(8);
    ASSERT_TRUE(Game::wait([&] { return !moves_left(); }, 60'000)); // they would change the prices after the game is saved
    game::set_speed(1);
    ASSERT_NO_FATAL_FAILURE(save());
    const auto file = quick_file().string() + ".minds";
    ASSERT_TRUE(fs::exists(file));
    std::map<int32_t, std::map<int32_t, int32_t>> kept;
    for (int p = 1; p <= kRivals; ++p) kept[p] = prices(p);
    ASSERT_FALSE(kept[1].empty());
    EXPECT_TRUE(mind->mind.memory(1).contains("note I had"));

    size_t n = server.count();
    silent = false;                             // for the next one; this one never gets an answer
    ASSERT_NO_FATAL_FAILURE(load());                // during the request
    for (int p = 1; p <= kRivals; ++p)
        for (const auto now = prices(p); const auto& [restaurant, percent] : kept[p]) EXPECT_TRUE(now.contains(restaurant) && now.at(restaurant) == percent) << p;
    EXPECT_FALSE(mind->mind.memory(1).empty());
    mind->waits = true;
    game::set_speed(8);                             // the last answer may have been to wait some hours
    ASSERT_TRUE(Game::wait([&] { return server.count() > n; }, 60'000));
    game::set_speed(1);
    EXPECT_TRUE(server.requests().at(n).body.contains("I had"));
    EXPECT_GT(nlohmann::json::parse(server.requests().at(n).body)["messages"].size(), 2u); // the conversation goes on

    // A saved game that somebody else has written over, and one with a damaged file, still load.
    { std::ofstream(file, std::ios::app) << "nonsense"; }
    ASSERT_NO_FATAL_FAILURE(load());
    EXPECT_TRUE(prices(1).empty());
    fs::remove(file);
    ASSERT_NO_FATAL_FAILURE(load());

    ASSERT_NO_FATAL_FAILURE(thinks());
    ASSERT_TRUE(mind->run([] { for (int p = 1; p <= kRivals; ++p) sim::game().rivals()->close_down(*sim::game().rivals()->rival(p).company()); }));
    silent = false;
    play(6);
    EXPECT_FALSE(guest::has_exited());
    n = server.count();
    play(6);
    EXPECT_EQ(server.count(), n) << "a bankrupt boss is not asked any more";
    ASSERT_NO_FATAL_FAILURE(load());                // where they live again

    ASSERT_NO_FATAL_FAILURE(thinks());
    quit();
}

TEST_F(LlmGame, ReturningToMenuCancelsRunningAndQueuedRequests) {
    static FakeServer server(llm::test::ways().at("silent"));
    auto c = config(server.address());
    c.requests_a_day = 0;
    c.timeout = 300s;
    ASSERT_NO_FATAL_FAILURE(begin(c));
    mind->waits = false;
    using State = sim::RivalMind::State;
    ASSERT_TRUE(Game::wait([] {
        for (int p = 1; p <= kRivals; ++p) if (mind->mind.state(p) != State::Thinking) return false;
        return server.count() == 1;
    }, 60'000));

    MainThread::run([] {
        next_menu_page() = sim::MenuPage::Main;
        sim::game().goes_on() = 0;
    });
    ASSERT_TRUE(Game::wait([] { return !Game::object() && Game::menu_ready(); }, 60'000));
    EXPECT_FALSE(mind->mind.status().thinking);
    EXPECT_EQ(server.count(), 1u);
    for (int p = 1; p <= kRivals; ++p) {
        EXPECT_EQ(mind->mind.state(p), State::WantsView);
        EXPECT_FALSE(sim::mind_decides(p));
    }
    quit();
}

TEST_F(LlmGame, ServerStopsAndComesBack) {
    auto server = std::make_unique<FakeServer>(llm::test::player);
    const std::string address = server->address();
    auto c = config(address);
    c.requests_a_day = 0;
    c.rest = c.longest_rest = 2s;                   // so that all of them get a turn meanwhile
    ASSERT_NO_FATAL_FAILURE(begin(c));
    play(3);
    EXPECT_GT(server->count(), 0u);
    server.reset();
    game::set_speed(8);
    ASSERT_TRUE(Game::wait([] { return !mind->mind.status().error.empty(); }, 60'000));
    ASSERT_TRUE(Game::wait([] { return !sim::mind_decides(1) && !sim::mind_decides(2); }, 60'000)) << "the game has to take over";
    play(6);
    server = std::make_unique<FakeServer>(llm::test::player, std::atoi(address.c_str() + address.rfind(':') + 1));
    ASSERT_TRUE(server->ok());
    ASSERT_TRUE(Game::wait([&] { return server->count() > 0 && mind->mind.status().answers; }, 60'000));
    play(3);
    EXPECT_TRUE(mind->mind.status().error.empty());
    quit();
}

int main(int argc, char** argv) {
    testing::InitGoogleTest(&argc, argv);
    const int result = RUN_ALL_TESTS();
    std::fflush(nullptr);
    _exit(result);
}
