#include <gtest/gtest.h>
#include <limits>
#include <thread>
#include <utility>
#include <vector>
#include "sim/clock.h"
#include "sim/object.h"
#include "sim/random.h"
#include "sim/rounding.h"
using namespace pc2::sim;

namespace {
// Time passes only by waiting; paused clocks are resumed at once.
struct Ports final : ClockPorts {
    Clock& clock;
    int steps;
    uint32_t now = 0;
    std::vector<std::pair<ClockEvent, int>> events; // with the slot at that moment
    Ports(Clock& c, int n) : clock(c), steps(n) {}
    uint32_t game_ms() override { return now; }
    uint32_t real_ms() override { return now; }
    bool wait_game_ms(uint32_t ms) override { now += ms; return steps-- == 0; }
    void nap() override { clock.resume(); }
    void post(ClockEvent e) override { events.emplace_back(e, clock.slot); }
    void step_done() override {}
};
} // namespace

TEST(Clock, LastStepOfAYear) {
    Clock c;
    c.reset(2000);
    c.step_ms = kStepMs; c.quarter = 3; c.slot = 95; c.step = 11; c.days = 3;
    c.resume();
    Ports p(c, 1);
    run_clock(c, p);
    EXPECT_EQ(c.year, 2001); EXPECT_EQ(c.quarter, 0); EXPECT_EQ(c.shown_quarter, 0); EXPECT_EQ(c.days, 4);
    EXPECT_EQ(c.slot, 0); EXPECT_EQ(c.hour, 0); EXPECT_EQ(c.step, 0);
    using enum ClockEvent;
    EXPECT_EQ(p.events, (std::vector<std::pair<ClockEvent, int>>{{QuarterHour, 96}, {Hour, 0}}));
    EXPECT_TRUE(c.has_stopped());
}
TEST(Clock, StopsWhilePaused) {
    Clock c;
    c.reset(2000);
    c.request_stop();
    Ports p(c, 1);
    run_clock(c, p);
    EXPECT_TRUE(c.has_stopped()); EXPECT_EQ(c.step, 0);
}
TEST(Clock, SavedFieldsComeBack) {
    Clock c;
    c.reset(2012);
    c.quarter = 2; c.shown_quarter = 2; c.slot = 41; c.hour = 10; c.step = 5; c.shown_step = 5; c.days = 50; c.step_ms = 77;
    const auto bytes = save_clock(c, 2000);
    Clock d;
    load_clock(d, std::span(bytes).first<kClockBytes>());
    EXPECT_EQ(d.step_ms, kStepMs);
    d.step_ms = 77;
    EXPECT_EQ(save_clock(d, 2000), bytes);
}
TEST(Rounding, NumbersThatDoNotFitAreCutAsByTheProcessor) {
    EXPECT_EQ(truncate(-1.9), -1);
    EXPECT_EQ(truncate(4294967296.0 + 5), 5);
    EXPECT_EQ(truncate(1e300), 0);
    EXPECT_EQ(truncate(std::numeric_limits<double>::quiet_NaN()), 0);
}
TEST(SharedNumber, NoChangeIsLost) {
    double money = 0;
    const auto pay = [&money] { for (int i = 0; i < 200'000; ++i) change_shared(money, [](double m) { return m + 1; }); };
    std::thread other(pay);
    pay();
    other.join();
    EXPECT_EQ(money, 400'000);
}
