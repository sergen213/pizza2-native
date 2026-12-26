// Real games against a server that plays by simple rules (tests/llm/fake_server.h): prompt, answer, moves, results, next prompt.
#include "user.h"
#include <gtest/gtest.h>
#include <fstream>
#include <map>
#include <unistd.h>
#include "../llm/fake_server.h"
#include "llm/llm_mind.h"
#include "sim/items.h"
#include "sim/rival_mind_state.h"

using namespace pc2;
using namespace pc2::live;
using namespace std::chrono_literals;
namespace fs = std::filesystem;
namespace {
using llm::test::FakeServer, llm::test::Request, llm::test::Response;
using sim::Move, sim::MoveResult;
using State = sim::RivalMind::State;

// The computer players wait for the model here, so that the game goes the same way on a slow computer.
class Patient final : public sim::RivalMind {
public:
    llm::LlmMind mind;
    std::atomic<bool> waits{true};
    std::atomic<int> forgets{0};
    std::mutex lock;
    std::map<int32_t, std::vector<MoveResult>> results;

    Patient(llm::Config c, llm::LlmMind::Say say) : mind(std::move(c), std::move(say)) {}
    State state(int32_t player) override {
        if (const std::function<void()>* const w = work_.exchange(nullptr)) { (*w)(); done_ = true; }
        State s;
        for (const auto end = live::clock::now() + 10s; (s = mind.state(player)) == State::Thinking && waits && live::clock::now() < end;) std::this_thread::sleep_for(1ms);
        return s;
    }
    void look(sim::MindView&& v) override { mind.look(std::move(v)); }
    Move take(int32_t player) override { return mind.take(player); }
    void tell(int32_t player, MoveResult&& r) override {
        { const std::lock_guard l(lock); results[player].push_back(r); }
        mind.tell(player, std::move(r));
    }
    void forget_everything() override { ++forgets; mind.forget_everything(); }
    std::string memory(int32_t player) override { return mind.memory(player); }
    void remember(int32_t player, const std::string& text) override { mind.remember(player, text); }
    int count(Move::Kind k, MoveResult::Kind result = MoveResult::Kind::Done) {
        const std::lock_guard l(lock);
        int n = 0;
        for (const auto& [player, all] : results) n += int(std::ranges::count_if(all, [&](const MoveResult& r) { return r.move.kind == k && r.kind == result; }));
        return n;
    }
    // On the thread of the computer players.
    void run(const std::function<void()>& work) {
        done_ = false;
        work_ = &work;
        ASSERT_TRUE(Game::wait([&] { return done_.load(); }, 60'000)) << "the computer players do not think";
    }
private:
    std::atomic<const std::function<void()>*> work_{nullptr};
    std::atomic<bool> done_{false};
};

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
        ASSERT_TRUE(Game::wait([&] { return Game::running() && Game::view() == 1 && year() != 60'000 && mind->forgets > before; }, 60'000));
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
    static std::string question(const Request& r) { return nlohmann::json::parse(r.body)["messages"][1]["content"]; }
};
} // namespace

TEST_F(LlmGame, ThreeCompaniesForMoreThanADay) {
    static FakeServer server(llm::test::player);
    auto c = config(server.address());
    ASSERT_NO_FATAL_FAILURE(begin(c));
    std::map<int32_t, int32_t> before;
    mind->run([&] { for (int p = 1; p <= kRivals; ++p) before[p] = restaurants(p); });
    const auto began = live::clock::now();
    constexpr int kHours = 30;
    play(kHours);
    std::cout << kHours << " hours in " << std::chrono::duration<double>(live::clock::now() - began).count() << " s, " << server.count() << " requests\n";
    mind->run([&] {
        int opened = 0;
        for (int p = 1; p <= kRivals; ++p) opened += restaurants(p) - before[p];
        EXPECT_GE(opened, kRivals);
        for (int p = 1; p <= kRivals; ++p) EXPECT_FALSE(prices(p).empty()) << p;
    });
    for (const auto kind : {Move::Kind::OpenRestaurant, Move::Kind::SetPrices, Move::Kind::Advertise}) EXPECT_GE(mind->count(kind), kRivals) << int(kind);
    EXPECT_GE(mind->count(Move::Kind::Sabotage) + mind->count(Move::Kind::Sabotage, MoveResult::Kind::Failed), 1);
    EXPECT_GE(remarks, kRivals);

    // Never more than twelve a day for each, and nearly all of them.
    const auto requests = server.requests();
    EXPECT_LE(requests.size(), size_t(kRivals * 12 * 2) + 1);
    EXPECT_GE(requests.size(), size_t(kRivals * 8));
    int with_results = 0;
    size_t longest = 0;
    for (const Request& r : requests) {
        const std::string q = question(r);
        with_results += q.contains("open_restaurant") && q.contains(": done, restaurant ");
        longest = std::max(longest, r.body.size());
        EXPECT_FALSE(q.contains("could not be used")) << q;
    }
    EXPECT_GE(with_results, kRivals);
    EXPECT_LT(longest * 2 / 7, 3000u);
    std::cout << "longest request " << longest << " bytes\n";
    EXPECT_FALSE(guest::has_exited());
    quit();
}

// Saving, loading, a company's end and the end of the program while the model thinks.
TEST_F(LlmGame, EverythingCanHappenDuringARequest) {
    static std::atomic<bool> silent{false};
    static FakeServer server([](const Request& r) { Response a = llm::test::player(r); if (silent) a.end = Response::End::Silence; return a; });
    auto c = config(server.address());
    c.requests_a_day = 0;
    c.timeout = 300s;                               // on a slow computer as well
    ASSERT_NO_FATAL_FAILURE(begin(c));
    play(4);
    const auto thinks = [&] {
        silent = true; mind->waits = false;
        const size_t n = server.count();
        game::set_speed(8);                         // the last answer may have been to wait an hour
        ASSERT_TRUE(Game::wait([&] { return server.count() > n && mind->mind.status().thinking; }, 60'000));
        game::set_speed(1);
    };
    ASSERT_NO_FATAL_FAILURE(thinks());
    ASSERT_NO_FATAL_FAILURE(save());
    const auto file = quick_file().string() + ".minds";
    ASSERT_TRUE(fs::exists(file));
    std::map<int32_t, std::map<int32_t, int32_t>> kept;
    for (int p = 1; p <= kRivals; ++p) kept[p] = prices(p);
    ASSERT_FALSE(kept[1].empty());
    EXPECT_TRUE(mind->mind.memory(1).contains("note I had"));

    ASSERT_NO_FATAL_FAILURE(load());                // during the request
    for (int p = 1; p <= kRivals; ++p) EXPECT_EQ(prices(p), kept[p]) << p;
    EXPECT_FALSE(mind->mind.memory(1).empty());
    size_t n = server.count();
    silent = false; mind->waits = true;
    ASSERT_TRUE(Game::wait([&] { return server.count() > n; }, 60'000));
    EXPECT_TRUE(question(server.requests().at(n)).contains("Your note: I had"));
    EXPECT_TRUE(question(server.requests().at(n)).contains("Your last moves:"));

    // A saved game that somebody else has written over, and one with a damaged file, still load.
    { std::ofstream(file, std::ios::app) << "nonsense"; }
    ASSERT_NO_FATAL_FAILURE(load());
    EXPECT_TRUE(prices(1).empty());
    fs::remove(file);
    ASSERT_NO_FATAL_FAILURE(load());

    ASSERT_NO_FATAL_FAILURE(thinks());
    mind->run([] { for (int p = 1; p <= kRivals; ++p) sim::game().rivals()->close_down(*sim::game().rivals()->rival(p).company()); });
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
