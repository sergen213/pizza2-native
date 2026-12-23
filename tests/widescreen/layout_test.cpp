#include "game/widescreen_layout.h"
#include <gtest/gtest.h>
#include "game/game.h"

using namespace pc2;
namespace layout = game::layout;

TEST(LogicalWidth, FollowsTheWindowWithinTheLimitsOfTheArt) {
    Settings wide;
    wide.aspect = Aspect::Wide;
    const struct { int w, h, expected; } cases[] = {
        {1024, 768, 800}, {1280, 800, 960}, {1920, 1080, 1066}, {3840, 2160, 1066}, {2560, 1080, 1422}, {3440, 1440, 1432}, {5120, 1440, 2132},
        {7680, 1080, layout::kMaxWidth}, {1080, 1920, 800}, {1280, 1024, 800}, {0, 0, 800}, {1920, 0, 800}, {30000, 1, layout::kMaxWidth}};
    for (const auto& c : cases) EXPECT_EQ(game::logical_width(wide, c.w, c.h), c.expected) << c.w << "x" << c.h;
    for (int w = 640; w < 8000; w += 7) EXPECT_EQ(game::logical_width(wide, w, 1080) % 2, 0) << w; // the map buffer needs an even width
    Settings original;
    original.aspect = Aspect::Original;
    EXPECT_EQ(game::logical_width(original, 3840, 1080), 800);
}
TEST(Zoom, NeverShowsMoreThanTheSmallestCity) {
    for (int width = 800; width <= layout::kMaxWidth; width += 2) {
        const int zoom = layout::max_zoom(width);
        EXPECT_GE(zoom, 1) << width;
        EXPECT_LE((width - layout::kSidebar) << zoom, layout::kCityWidth) << width;
    }
    EXPECT_EQ(layout::max_zoom(800), 2);
    EXPECT_EQ(layout::max_zoom(1066), 2);
}
TEST(Lattice, FindsTheCellAtEveryOriginInsideAndOutsideTheGrid) {
    const layout::Lattice l{2080, 0, 16, 8}; // a restaurant
    for (int column = -40; column < 300; column += 13)
        for (int row = -40; row < 300; row += 17) {
            const layout::Cell c = l.at(l.x + (column - row) * 8, l.y + (column + row) * 4);
            EXPECT_EQ(c.column, column);
            EXPECT_EQ(c.row, row);
        }
}
TEST(RoomCamera, KeepsTheOriginalRangeWhileThePictureFillsTheView) {
    const layout::Range original = layout::room_camera(1193, 1309, 1154, 1953, 596);
    EXPECT_EQ(original.low, 1193);
    EXPECT_EQ(original.high, 1309);
    const layout::Range centred = layout::room_camera(1193, 1128, 1154, 1953, 1196);
    EXPECT_EQ(centred.low, centred.high);
    EXPECT_LE(std::abs((1154 - centred.low) - (centred.low + 1196 - 1953)), 1); // equal margins
}
TEST(Runs, ExpandsKeyRunsAndRejectsOtherSizes) {
    const uint8_t data[] = {1, 2, 0xf5, 3, 4, 0xf5, 1};
    EXPECT_EQ(layout::unpack_runs(data, 0xf5, 7), (std::vector<uint8_t>{1, 2, 0xf5, 0xf5, 0xf5, 4, 0xf5}));
    EXPECT_TRUE(layout::unpack_runs(data, 0xf5, 8).empty());
    EXPECT_EQ(layout::unpack_runs(data, 0xf5, 4).size(), 4u);
}

namespace {
// Texture with a period of 50 columns between two distinct ends.
layout::Picture bar(int width) {
    layout::Picture p{width, 8, {}};
    for (int y = 0; y < p.height; ++y)
        for (int x = 0; x < width; ++x) p.pixels.push_back(uint16_t(x < 30 ? 0xf800 : x >= width - 30 ? 0x001f : ((x % 50) * 31 / 50) << 11 | y));
    return p;
}
} // namespace
TEST(Stretch, CoversTheWholeWidthAndKeepsBothEnds) {
    const layout::Picture art = bar(400);
    for (const int extra : {0, 2, 37, 50, 160, 266, 600, 1450}) {
        const auto pieces = layout::stretch(art, 40, 360, extra);
        int at = 0;
        for (const layout::Piece& p : pieces) {
            EXPECT_EQ(p.left, at);
            EXPECT_GE(p.right, p.left);
            EXPECT_GE(p.left - p.shift, 0);              // never outside the picture
            EXPECT_LE(p.right - p.shift, art.width);
            at = p.right;
        }
        EXPECT_EQ(at, art.width + extra);
        EXPECT_EQ(pieces.front().shift, 0);
        EXPECT_EQ(pieces.back().shift, extra);
        EXPECT_GE(pieces.front().right, 40);
        EXPECT_LE(pieces.back().left - extra, 360);
    }
}
TEST(Stretch, HidesTheSeamsWhereTheTextureAllowsIt) {
    const layout::Picture art = bar(400);
    const auto pieces = layout::stretch(art, 40, 360, 250);
    for (size_t i = 1; i < pieces.size(); ++i)          // the texture goes on as if nothing was inserted
        EXPECT_EQ((pieces[i].left - pieces[i].shift) % 50, (pieces[i - 1].right - pieces[i - 1].shift) % 50);
}
TEST(EdgeColours, AveragesTheEdgeAndIgnoresTheRest) {
    layout::Picture art{64, 100, std::vector<uint16_t>(6400, 0x001f)};
    for (int y = 0; y < 100; ++y) for (int x = 0; x < layout::kEdgeColumns; ++x) art.pixels[size_t(y * 64 + x)] = uint16_t(10 << 11);
    const auto left = layout::edge_colours(art, 0), right = layout::edge_colours(art, 64 - layout::kEdgeColumns);
    ASSERT_EQ(left.size(), 100u);
    for (const uint16_t c : left) { EXPECT_NEAR(c >> 11, 10, 1); EXPECT_EQ(c & 31, 0); }
    for (const uint16_t c : right) EXPECT_NEAR(c & 31, 31, 1);
    EXPECT_TRUE(layout::edge_colours({64, 100, {}}, 0).empty());
}
