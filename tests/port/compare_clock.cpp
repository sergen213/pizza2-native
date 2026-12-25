#include "compare.h"
#include <cstring>
#include "installed.h"
#include "port/port.h"
#include "sim/clock.h"

using namespace pc2;
using namespace pc2::live;
namespace {
class ClockCompare : public Compare {};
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
} // namespace

TEST_F(ClockCompare, ClockOverTwoYears) {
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
    on_guest([&] { guest::call(0x4dd2d0, {object}); });
    done = true;
    waker.join();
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

TEST_F(ClockCompare, LifeOfAClock) {
    static Hash threads;
    replace(0x54f167, [](guest::Call& c) { for (int i = 0; i < 3; ++i) threads.add(c.args[i]); c.r.eax = 1; }, 0);  // instead of a thread
    on_guest([] {
        constexpr guest::addr kStartYear = 0x57dfbc;
        const Installed native(port::install_clock);
        const guest::addr object = guest::alloc(kObject);
        const auto run = [object] {
            Hash h;
            const auto state = [&] { h.add_bytes(guest::ptr(object), kObject); h.add(guest::ref<uint32_t>(kStartYear)); };
            std::memset(guest::ptr(object), 0x5a, kObject);
            h.add(guest::thiscall(0x4dd270, object, {0}));
            h.add(threads.value());
            state();
            guest::thiscall(0x4dd4d0, object);
            state();
            guest::thiscall(0x4dd4e0, object);
            state();
            for (const uint32_t year : {2017u, 0x12345u, 1999u}) { guest::thiscall(0x4dd650, object, {year}); state(); }
            std::memset(guest::ptr(object + kFields), 0x77, kObject - kFields);
            guest::thiscall(0x4dd4a0, object);
            state();
            for (const uint32_t stopped : {1u, 0u}) {               // the second one waits four seconds for a thread that does not answer
                std::memset(guest::ptr(object + kFields), 0x33, kObject - kFields);     // the table of the class stays: the original sets it again
                guest::ref<uint32_t>(object + 0x24) = stopped;
                guest::thiscall(0x4dd670, object);
                state();
            }
            return h.value();
        };
        CompareOptions o;
        o.timeout_ms = 200'000;
        const Comparison c = native.compare(run, o);
        EXPECT_TRUE(c) << c;
        EXPECT_FALSE(native.compare_with_nothing(run, o));
    });
}
TEST_F(ClockCompare, SavedClock) {
    constexpr guest::addr kStartYear = 0x57dfbc, kSaveVersion = 0x57c668;
    const guest::addr object = guest::alloc(kObject);
    auto& original = guest::ref<sim::Clock>(object + kFields);
    original = {.year = 2017, .shown_step = 8, .hour = 23, .shown_quarter = 3, .days = 0x1234, .total_hours = 0x89abcdef, .step = 11, .step_ms = 999, .quarter = 1, .slot = 94};
    guest::ref<uint32_t>(kStartYear) = 2005;
    replace(0x54cc2b, stream_write, 8);
    replace(0x54cbc1, stream_read, 8);
    on_guest([&] { guest::thiscall(0x4dd4f0, object, {0x1000}); });
    const auto native = sim::save_clock(original, 2005);
    EXPECT_EQ(g_stream, std::vector<uint8_t>(native.begin(), native.end()));

    for (const int version : {45, 46}) {
        original = {};
        guest::ref<uint32_t>(kStartYear) = 1;
        guest::ref<int32_t>(kSaveVersion) = version;
        g_read_at = 0;
        on_guest([&] { guest::thiscall(0x4dd590, object, {0x1000}); });
        sim::Clock loaded;
        sim::load_clock(loaded, std::span(native).first<sim::kClockBytes>());
        EXPECT_TRUE(same(original, loaded)) << version;
        const bool has_year = version >= sim::kFirstVersionWithStartYear;
        EXPECT_EQ(g_read_at, sim::kClockBytes + (has_year ? sim::kStartYearBytes : 0)) << version;
        EXPECT_EQ(guest::ref<uint32_t>(kStartYear), has_year ? 2005 : sim::kDefaultStartYear) << version;
    }
}
