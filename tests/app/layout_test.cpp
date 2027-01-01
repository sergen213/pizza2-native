 #include <gtest/gtest.h>
 #include <SDL3/SDL_events.h>
 #include "app/display.h"
 #include "app/layout.h"
 #include "app/options.h"

using pc2::app::Layout;
namespace {
constexpr int kSplit = 596;
struct Window { int w, h; };
constexpr Window kWide[] = {{1280, 800}, {1920, 1080}, {2560, 1440}, {1366, 768}, {2560, 1080}, {3440, 1440}, {5120, 1440}, {3840, 2160}};
int column(const Layout& l, double px) { return int(std::floor(l.guest_x(px))); }
} // namespace

TEST(Layout, SplitMenuEndsAtTheRightEdge) {
    for (const auto [w, h] : kWide) {
        Layout l = Layout::fit(w, h, 0, 800, 600, false);
        l.split_at(kSplit, w);
        EXPECT_NEAR(l.window_x(800), w, 0.51) << w << 'x' << h;
        EXPECT_EQ(column(l, w - 0.5), 799) << w << 'x' << h;
    }
}
TEST(Layout, EveryColumnOfTheSplitMenuIsHitWhereItIsShown) {
    for (const auto [w, h] : kWide) {
        Layout l = Layout::fit(w, h, 0, 800, 600, false);
        l.split_at(kSplit, w);
        for (int x = 0; x < 800; ++x) EXPECT_EQ(column(l, l.window_x(x + 0.5)), x) << w << 'x' << h;
    }
}
TEST(Layout, WhereTheMenuUsedToBeNothingIsHit) {
    for (const auto [w, h] : kWide) {
        Layout l = Layout::fit(w, h, 0, 800, 600, false);
        const double from = l.window_x(kSplit);
        l.split_at(kSplit, w);
        for (double px = from; px < l.column_x; ++px) ASSERT_EQ(column(l, px), kSplit - 1) << w << 'x' << h << " at " << px;
    }
}
 TEST(Layout, StationaryPointerTracksResizeAndDensity) {
     pc2::app::DisplayPointer p;
     SDL_Event e{};
     e.type = SDL_EVENT_MOUSE_MOTION;
     e.motion.x = 768; e.motion.y = 378;
     ASSERT_TRUE(p.remap(Layout{}, 1, &e));
     EXPECT_EQ(p.guest_x, 768);
     EXPECT_EQ(p.guest_y, 378);
     ASSERT_TRUE(p.remap(Layout::fit(960, 720, 0, 800, 600, false), 1));
     EXPECT_EQ(p.guest_x, 640);
     EXPECT_EQ(p.guest_y, 315);
     ASSERT_TRUE(p.remap(Layout::fit(1200, 900, 0, 800, 600, false), 1.5f));
     EXPECT_EQ(p.guest_x, 768);
     EXPECT_EQ(p.guest_y, 378);
     EXPECT_EQ(p.px, 1152);
     EXPECT_EQ(p.py, 567);
 }
 TEST(Layout, WheelTargetsItsOwnPositionAcrossSplitAndSkipsRelativeDrag) {
     pc2::app::DisplayPointer p;
     Layout l = Layout::fit(1800, 900, 0, 800, 600, false);
     l.split_at(kSplit, 1800);
     SDL_Event e{};
     e.type = SDL_EVENT_MOUSE_WHEEL;
     e.wheel.mouse_x = 1100; e.wheel.mouse_y = 170;
     ASSERT_TRUE(p.remap(l, 1.5f, &e));
     EXPECT_EQ(p.guest_x, 700);
     EXPECT_EQ(p.guest_y, 170);
     p.relative = true;
     e.wheel.mouse_x = 30;
     EXPECT_FALSE(p.remap(l, 1.5f, &e));
     EXPECT_FALSE(p.remap(Layout{}, 1));
     EXPECT_EQ(p.guest_x, 700);
     p.relative = false;
     l = Layout::fit(2100, 900, 0, 800, 600, false);
     l.split_at(kSplit, 2100);
     ASSERT_TRUE(p.remap(l, 1.5f));
     EXPECT_EQ(p.guest_x, kSplit - 1);
     p.inside = false;
     EXPECT_FALSE(p.remap(Layout{}, 1));
     EXPECT_EQ(p.guest_x, kSplit - 1);
 }
 TEST(Options, BenchmarkRequiresDisplayInEitherOrder) {
     pc2::Paths paths;
     paths.config = "/dev/null";
     pc2::Settings settings;
     char program[] = "pizza2-native", headless[] = "--headless", benchmark[] = "--benchmark", seconds[] = "5";
     char* first[] = {program, headless, benchmark, seconds};
     char* last[] = {program, benchmark, seconds, headless};
     for (auto argv : {first, last}) {
         const auto c = pc2::app::parse(4, argv, paths, settings);
         EXPECT_NE(c.error.find("--benchmark"), std::string::npos);
         EXPECT_NE(c.error.find("--headless"), std::string::npos);
     }
     const auto timed = pc2::app::parse(3, last, paths, settings);
     EXPECT_TRUE(timed.error.empty()) << timed.error;
     EXPECT_TRUE(timed.benchmark);
     EXPECT_EQ(timed.benchmark_seconds, 5);
     char script[] = "--script", file[] = "input.txt";
     char* replay[] = {program, headless, script, file};
     const auto headless_replay = pc2::app::parse(4, replay, paths, settings);
     EXPECT_TRUE(headless_replay.error.empty()) << headless_replay.error;
     EXPECT_TRUE(headless_replay.headless);
     EXPECT_EQ(headless_replay.script, file);
 }
TEST(Layout, APictureInOnePieceMapsBothWays) {
    for (const Window v : {Window{800, 600}, {1280, 1024}, {1080, 1920}, {1920, 1080}}) {
        const Layout l = Layout::fit(v.w, v.h, 100, 800, 600, false); // a view that starts at column 100
        for (int x = 100; x < 900; ++x) ASSERT_EQ(column(l, l.window_x(x + 0.5)), x);
        for (int y = 0; y < 600; ++y) ASSERT_EQ(int(std::floor(l.guest_y(l.window_y(y + 0.5)))), y);
    }
}
