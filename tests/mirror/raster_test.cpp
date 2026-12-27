#include <gtest/gtest.h>
#include <cstring>
#include "mirror/internal.h"

using namespace pc2;
using namespace pc2::mirror;
namespace {
constexpr uint16_t kRed = 0xf800, kGreen = 0x07c0, kBlue = 0x001f, kWhite = 0xffdf;
Image keyed(int w, int h, std::vector<uint16_t> px, uint16_t key) {
    Image m;
    m.w = w; m.h = h; m.bpp = 16; m.flags = formats::kKeyed; m.key = key;
    m.bytes.resize(px.size() * 2);
    std::memcpy(m.bytes.data(), px.data(), m.bytes.size());
    decode(m);
    return m;
}
struct Raster : testing::Test {
    std::vector<uint16_t> px = std::vector<uint16_t>(8 * 4, 0);
    View view{px.data(), 8, 4, 8};
    uint16_t at(int x, int y) const { return px[size_t(y * 8 + x)]; }
};
} // namespace

TEST_F(Raster, DecodesRunsAndAlphaLikeTheGame) {
    Image m;
    m.w = 4; m.h = 2; m.bpp = 8; m.flags = formats::kAlpha;
    m.palette[1] = 0x7c00; m.palette[2] = 0x7fff; // alpha palettes stay 555
    m.bytes = {0, 1, 60, 1, 32, 2, 0, 1, /* row 2 */ 0, 4};
    decode(m);
    ASSERT_NE(m.hash, 0u);
    EXPECT_FALSE(m.opaque);
    draw_image(view, m, 1, 1, {0, 0, 8, 4});
    EXPECT_EQ(at(1, 1), 0);
    EXPECT_EQ(at(2, 1), kRed);
    EXPECT_EQ(at(3, 1), 16 << 11 | 16 << 6 | 16); // 31 * 8 / 15, green without its lowest bit
    EXPECT_EQ(at(4, 1), 0);
}
TEST_F(Raster, TruncatedDataDrawsNothing) {
    Image m;
    m.w = 4; m.h = 2; m.bpp = 8; m.flags = formats::kRle; m.key = 0;
    m.bytes = {0, 4, 5};
    decode(m);
    EXPECT_EQ(m.hash, 0u);
    draw_image(view, m, 0, 0, {0, 0, 8, 4});
    EXPECT_EQ(px, std::vector<uint16_t>(32, 0));
}
TEST_F(Raster, ClipsOnEverySide) {
    const Image m = keyed(4, 4, std::vector<uint16_t>(16, kBlue), 0);
    draw_image(view, m, -2, -2, {1, 0, 8, 4});
    draw_image(view, m, 6, 2, {0, 0, 100, 3});
    EXPECT_EQ(std::count(px.begin(), px.end(), kBlue), 2 + 2);
    EXPECT_EQ(at(1, 0), kBlue);
    EXPECT_EQ(at(7, 2), kBlue);
    EXPECT_EQ(at(0, 0), 0);
}
// A mark on the small map differed in every picture, and after four of them the art of the window around it was not used any more.
TEST_F(Raster, ForgetsTheEndOfShortRowsLikeTheGame) {
    Image m;
    m.w = 7; m.h = 4; m.bpp = 8; m.flags = formats::kKeyed; m.key = 0; m.sprite = true;
    m.guest = 0x1002;                                   // the rows begin two, three, none and one pixels before an address that can be divided by four
    m.palette[1] = kRed;
    m.bytes.assign(28, 1);
    decode(m);
    draw_image(view, m, 0, 0, {0, 0, 8, 4});
    for (int y = 0; y < 4; ++y) for (int x = 0; x < 8; ++x) EXPECT_EQ(at(x, y), x < 7 ? kRed : 0) << x << ',' << y;
    std::fill(px.begin(), px.end(), uint16_t(0));
    draw_image(view, m, 0, 0, {0, 0, 5, 4});            // no group of four is left behind the first pixels
    for (const auto& [y, drawn] : {std::pair{0, 2}, {1, 3}, {2, 5}, {3, 5}})
        for (int x = 0; x < 8; ++x) EXPECT_EQ(at(x, y), x < drawn ? kRed : 0) << x << ',' << y;
    m.sprite = false;                                   // pictures are drawn as a whole
    draw_image(view, m, 0, 0, {0, 0, 5, 4});
    EXPECT_EQ(std::count(px.begin(), px.end(), kRed), 20);
}
TEST_F(Raster, IsoViewSamplesEveryNthPixel) {
    std::vector<uint16_t> source(8 * 8);
    for (size_t i = 0; i < source.size(); ++i) source[i] = uint16_t(i + 1);
    const Image m = keyed(8, 8, source, 0);
    draw_iso(view, m, -1, 2, 1, Cmd::Draw); // screen x, y is buffer pixel 2x, 2y
    EXPECT_EQ(at(0, 1), 2);
    EXPECT_EQ(at(1, 1), 4);
    EXPECT_EQ(at(0, 2), 18);
    EXPECT_EQ(at(0, 0), 0);
}
TEST_F(Raster, RevealFillsOnlyWhatIsStillVisible) {
    const Image person = keyed(4, 1, {kRed, 0, kRed, kRed}, 0), wall = keyed(1, 1, {kWhite}, 0);
    draw_iso(view, person, 0, 0, 0, Cmd::Marker);
    draw_iso(view, wall, 2, 0, 0, Cmd::Draw);
    draw_iso(view, person, 0, 0, 0, Cmd::Reveal);
    EXPECT_EQ(at(0, 0), kRed);
    EXPECT_EQ(at(1, 0), 0);
    EXPECT_EQ(at(2, 0), kWhite);
    EXPECT_EQ(at(3, 0), kRed);
}
TEST(Differences, CoverEveryChangedPixelAndSkipTheIgnoredArea) {
    constexpr int W = 100, H = 50;
    std::vector<uint16_t> a(W * H), b(W * H);
    b[0] = b[99] = b[W * 20 + 5] = b[W * 49 + 60] = kGreen;
    const auto boxes = differences({a.data(), W, H, W}, b.data(), W, {55, 45, 65, 50});
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x)
            if (a[size_t(y * W + x)] != b[size_t(y * W + x)]) {
                const bool covered = std::any_of(boxes.begin(), boxes.end(), [&](const Box& d) { return d.contains({x, y, x + 1, y + 1}); });
                EXPECT_EQ(covered, y != 49) << x << ',' << y;
            }
}
