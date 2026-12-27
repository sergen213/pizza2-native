#include <gtest/gtest.h>
#include <algorithm>
#include <limits>
#include <random>
#include <thread>
#include <utility>
#include <vector>
#include "sim/clock.h"
#include "sim/mixing.h"
#include "sim/object.h"
#include "sim/random.h"
#include "sim/rounding.h"
#include "sim/runs.h"
#include "sim/view_rows.h"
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

// ---- the inner loops of a town, against the plain way of writing them -------------------------------------------------
TEST(ViewRows, DarkenAndSplitLikeOnePixelAfterTheOther) {
    std::minstd_rand random(1);
    for (const int32_t step : {1, 2, 4}) for (const int32_t count : {0, 1, 7, 8, 9, 31, 200}) {
        SCOPED_TRACE(testing::Message() << count << " pixels, step " << step);
        // Exactly as large as what may be read, so that AddressSanitizer sees one byte more.
        std::vector<ViewPixel> from(size_t(std::max(1 + (count - 1) * step, 0)));
        for (ViewPixel& p : from) p = {uint16_t(random()), uint8_t(random())};
        const int8_t(&pattern)[4] = kLightPattern[random() % 4];
        const auto size = size_t(count);
        std::vector<uint16_t> seen(size), darker(size), colours(size);
        std::vector<uint8_t> lights(size);
        darken_view_row(from.data(), step, count, pattern, seen.data());
        split_view_row(from.data(), step, count, colours.data(), lights.data());
        for (int32_t i = 0; i < count; ++i) {
            const ViewPixel p = from[size_t(i * step)];
            const int32_t light = (std::min(p.light + pattern[i & 3], 255) & 255) >> 3;
            darker[size_t(i)] = uint16_t((p.colour >> 11) * light >> 5 << 11 | (p.colour >> 6 & 31) * light >> 5 << 6 | (p.colour & 31) * light >> 5);
            EXPECT_EQ(colours[size_t(i)], p.colour) << i;
            EXPECT_EQ(lights[size_t(i)], p.light) << i;
        }
        EXPECT_EQ(seen, darker);
    }
}
TEST(ViewRows, PixelsArePutSideBySide) {
    std::vector<uint16_t> colours(256);
    std::vector<uint8_t> numbers(23);
    for (size_t i = 0; i < colours.size(); ++i) colours[i] = uint16_t(i * 257 + 3);
    for (size_t i = 0; i < numbers.size(); ++i) numbers[i] = uint8_t(i * 37);
    for (size_t count = 0; count <= numbers.size(); ++count) {
        std::vector<ViewPixel> to(count);
        put_view_pixels(to.data(), numbers.data(), int32_t(count), colours.data(), 0xa5);
        for (size_t i = 0; i < count; ++i) EXPECT_TRUE(to[i].colour == colours[numbers[i]] && to[i].light == 0xa5) << i << " of " << count;
    }
}
TEST(RowReader, FindsTheSamePixelsInGroupsAndOneByOne) {
    std::minstd_rand random(2);
    constexpr uint8_t kKey = 9;
    for (int32_t round = 0; round < 300; ++round) {
        // A row of runs and visible pixels, without and with coverage.
        std::vector<uint8_t> plain, covered;
        int32_t width = 0;
        for (size_t part = 0; part < 1 + random() % 6; ++part) {
            if (random() % 2) {
                const auto run = uint8_t(1 + random() % 40);
                plain.insert(plain.end(), {kKey, run});
                covered.insert(covered.end(), {0, run});
                width += run;
            } else for (size_t n = 1 + random() % 60; n; --n, ++width) {
                plain.push_back(uint8_t(10 + random() % 200));
                covered.insert(covered.end(), {uint8_t(1 + random() % 60), uint8_t(random() % 3)});
            }
        }
        const auto from = int32_t(random() % size_t(width)), to = from + int32_t(random() % size_t(width - from + 1));
        std::vector<int32_t> single, grouped;
        RowReader<uint8_t, false> one(plain.data(), kKey), groups(plain.data(), kKey);
        one.skip_to(from);
        one.read_to(to, [&](int32_t x, const uint8_t* p) { single.push_back(x << 8 | *p); });
        groups.skip_to(from);
        groups.read_groups_to(to, [&](int32_t x, const uint8_t* p, int32_t count) { for (int32_t i = 0; i < count; ++i) grouped.push_back((x + i) << 8 | p[i]); });
        EXPECT_EQ(single, grouped);
        EXPECT_EQ(one.end(width), plain.data() + plain.size());
        EXPECT_EQ(groups.end(width), plain.data() + plain.size());
        RowReader<uint8_t, true> skips(covered.data(), 0), reads(covered.data(), 0);
        skips.skip_to(from);
        reads.read_to(from, [](int32_t, const uint8_t*) {});
        EXPECT_EQ(skips.at(), reads.at());
        EXPECT_EQ(skips.x(), reads.x());
        EXPECT_EQ(skips.end(width), covered.data() + covered.size());
    }
}
