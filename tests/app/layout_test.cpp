#include <gtest/gtest.h>
#include "app/layout.h"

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
TEST(Layout, APictureInOnePieceMapsBothWays) {
    for (const Window v : {Window{800, 600}, {1280, 1024}, {1080, 1920}, {1920, 1080}}) {
        const Layout l = Layout::fit(v.w, v.h, 100, 800, 600, false); // a view that starts at column 100
        for (int x = 100; x < 900; ++x) ASSERT_EQ(column(l, l.window_x(x + 0.5)), x);
        for (int y = 0; y < 600; ++y) ASSERT_EQ(int(std::floor(l.guest_y(l.window_y(y + 0.5)))), y);
    }
}
