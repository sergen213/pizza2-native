// The original functions decide what is right: they run in the user's own program, at its main menu, and the native ones have
// to do the same. One session per process.
#include "live_game.h"
#include <cstring>
#include <gtest/gtest.h>
#include <mutex>
#include <unistd.h>
#include <vector>
#include "runtime/internal.h"
#include "runtime/sync.h"
#include "sim/clock.h"
#include "sim/random.h"

using namespace pc2;
using namespace pc2::live;
namespace fs = std::filesystem;
namespace {
class Compare : public testing::Test {
protected:
    static inline Game* game;
    fs::path dir;
    void SetUp() override {
        if (!std::getenv("PC2_GAME_DIR")) GTEST_SKIP() << "PC2_GAME_DIR is not set";
        dir = fs::temp_directory_path() / ("pc2-port-" + std::to_string(getpid()));
        fs::create_directories(dir);
        game = new Game;
        game->native_code = false;
        ASSERT_TRUE(game->start(std::getenv("PC2_GAME_DIR"), dir)) << game->error;
        ASSERT_TRUE(game->to_menu());
    }
    void TearDown() override { if (!dir.empty()) { std::error_code ec; fs::remove_all(dir, ec); } }
    static bool on_guest_thread(guest::addr entry, guest::addr param) {
        const uint32_t thread = guest::create_thread(entry, param, 0, false, nullptr);
        const bool done = guest::wait_objects({&thread, 1}, false, 120'000) == 0;
        guest::handles().close(thread);
        return done;
    }
    static void replace(guest::addr function, guest::Handler handler, uint32_t arg_bytes) {
        const uint32_t distance = guest::make_thunk("test", handler, arg_bytes) - (function + 5);
        guest::ref<uint8_t>(function) = 0xe9;
        std::memcpy(guest::ptr<uint8_t>(function + 1), &distance, 4);
    }
};

int g_random_checks = 0, g_random_errors = 0;
void compare_random(guest::Call&) {
    constexpr guest::addr kSeed = 0x54f0d5, kNext = 0x54f0e2, kInRange = 0x4034d0;
    const auto check = [](uint32_t original, uint32_t native) { ++g_random_checks; g_random_errors += original != native; };
    sim::Random r; // both unseeded: the original's state of a new thread
    for (int i = 0; i < 1000; ++i) check(guest::call(kNext), uint32_t(r.next()));
    constexpr std::pair<int32_t, uint32_t> kRanges[] = {{0, 0}, {0, 1}, {0, 7}, {1, 100}, {0, 32766}, {0, 32767}, {5, 1'000'000}, {0, 0x7fffffff},
                                                        {0, 0xffffffff}, {-5, 5}, {-20, uint32_t(-10)}, {10, 3}};
    for (const uint32_t seed : {0u, 1u, 12345u, 0x7fffffffu, 0xffffffffu}) {
        guest::call(kSeed, {seed});
        r.seed(seed);
        for (int i = 0; i < 2000; ++i)
            for (const auto& [low, high] : kRanges) check(guest::call(kInRange, {uint32_t(low), high}), r.in_range(low, high));
    }
}

// ---- clock ----
constexpr uint32_t kObject = 0x28, kFields = 4, kQuarterHour = 0xfffe79f7, kHour = 0xfffe79de;
struct Moment { uint32_t message; sim::Clock clock; };
bool same(const sim::Clock& a, const sim::Clock& b) { return sim::save_clock(a, 0) == sim::save_clock(b, 0); }
sim::Clock* g_clock;
std::vector<Moment> g_original;
size_t g_moments;
void record(guest::Call& c) {
    if (g_original.size() < g_moments && (c.args[0] == kQuarterHour || c.args[0] == kHour)) {
        g_original.push_back({c.args[0], *g_clock});
        if (g_original.size() == g_moments) g_clock->request_stop();
    }
    c.r.eax = 0;
}
struct NativePorts final : sim::ClockPorts {
    sim::Clock& clock;
    std::vector<Moment> moments;
    uint32_t now = 0;
    explicit NativePorts(sim::Clock& c) : clock(c) {}
    uint32_t game_ms() override { return now; }
    uint32_t real_ms() override { return 0; }
    bool wait_game_ms(uint32_t ms) override { now += ms; return false; }
    void nap() override { clock.resume(); }
    void post(sim::ClockEvent e) override {
        moments.push_back({e == sim::ClockEvent::Hour ? kHour : kQuarterHour, clock});
        if (moments.size() == g_moments) clock.request_stop();
    }
    void step_done() override {}
};
sim::Clock before_new_year() {
    sim::Clock c;
    c.reset(1999);
    c.step_ms = 1; c.quarter = c.shown_quarter = 2; c.slot = 50; c.step = 7; c.days = 65535; // days wrap at midnight
    return c;
}

std::vector<uint8_t> g_stream;
size_t g_read_at = 0;
void stream_write(guest::Call& c) { const auto* p = guest::ptr<uint8_t>(c.args[0]); g_stream.insert(g_stream.end(), p, p + c.args[1]); c.r.eax = c.r.ecx; }
void stream_read(guest::Call& c) { std::memcpy(guest::ptr(c.args[0]), &g_stream.at(g_read_at), c.args[1]); g_read_at += c.args[1]; c.r.eax = c.r.ecx; }
guest::addr g_object;
void original_save(guest::Call&) { guest::thiscall(0x4dd4f0, g_object, {0x1000}); }
void original_load(guest::Call&) { guest::thiscall(0x4dd590, g_object, {0x1000}); }
} // namespace

TEST_F(Compare, Random) {
    ASSERT_TRUE(on_guest_thread(guest::make_thunk("compare", compare_random, 4), 0));
    EXPECT_EQ(g_random_checks, 1000 + 5 * 2000 * 12);
    EXPECT_EQ(g_random_errors, 0);
}

TEST_F(Compare, ClockOverTwoYears) {
    // Nine days of 96 quarter hours and 24 hours: two new years, and one wrap of the day counter.
    g_moments = 9 * (96 + 24);
    const guest::addr object = guest::alloc(kObject);
    g_clock = guest::ptr<sim::Clock>(object + kFields);
    *g_clock = before_new_year();
    replace(0x528190, record, 8);
    ASSERT_EQ(guest::ref<uint32_t>(game::kGame), 0u); // no game: the clock has nobody else to call
    std::atomic<bool> done{false};
    std::thread waker([&] { while (!done) { g_clock->resume(); std::this_thread::sleep_for(ms(1)); } });
    game::set_speed(8);
    const bool finished = on_guest_thread(0x4dd2d0, object);
    done = true;
    waker.join();
    ASSERT_TRUE(finished);
    EXPECT_TRUE(g_clock->has_stopped());

    sim::Clock native = before_new_year();
    NativePorts ports(native);
    sim::run_clock(native, ports);
    ASSERT_EQ(g_original.size(), g_moments);
    ASSERT_EQ(ports.moments.size(), g_moments);
    for (size_t i = 0; i < g_moments; ++i) {
        ASSERT_EQ(g_original[i].message, ports.moments[i].message) << i;
        ASSERT_TRUE(same(g_original[i].clock, ports.moments[i].clock)) << i;
    }
    EXPECT_EQ(native.year, 2001);
    EXPECT_TRUE(same(*g_clock, native));
}

TEST_F(Compare, SavedClock) {
    constexpr guest::addr kStartYear = 0x57dfbc, kSaveVersion = 0x57c668;
    g_object = guest::alloc(kObject);
    auto& original = guest::ref<sim::Clock>(g_object + kFields);
    original = {.year = 2017, .shown_step = 8, .hour = 23, .shown_quarter = 3, .days = 0x1234, .reserved = 0x89abcdef, .step = 11, .step_ms = 999, .quarter = 1, .slot = 94};
    guest::ref<uint32_t>(kStartYear) = 2005;
    replace(0x54cc2b, stream_write, 8);
    replace(0x54cbc1, stream_read, 8);
    ASSERT_TRUE(on_guest_thread(guest::make_thunk("save", original_save, 4), 0));
    const auto native = sim::save_clock(original, 2005);
    EXPECT_EQ(g_stream, std::vector<uint8_t>(native.begin(), native.end()));

    for (const int version : {45, 46}) {
        original = {};
        guest::ref<uint32_t>(kStartYear) = 1;
        guest::ref<int32_t>(kSaveVersion) = version;
        g_read_at = 0;
        ASSERT_TRUE(on_guest_thread(guest::make_thunk("load", original_load, 4), 0));
        sim::Clock loaded;
        sim::load_clock(loaded, std::span(native).first<sim::kClockBytes>());
        EXPECT_TRUE(same(original, loaded)) << version;
        const bool has_year = version >= sim::kFirstVersionWithStartYear;
        EXPECT_EQ(g_read_at, sim::kClockBytes + (has_year ? sim::kStartYearBytes : 0)) << version;
        EXPECT_EQ(guest::ref<uint32_t>(kStartYear), has_year ? 2005 : sim::kDefaultStartYear) << version;
    }
}

int main(int argc, char** argv) {
    testing::InitGoogleTest(&argc, argv);
    const int result = RUN_ALL_TESTS();
    std::fflush(nullptr);
    _exit(result); // guest threads are still running
}
