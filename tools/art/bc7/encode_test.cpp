#include <gtest/gtest.h>
#include <cmath>
#include "encode.h"

using namespace pc2;
namespace {
// A slope of colour whose left half fades out; an odd size, so that blocks and levels do not come out even.
formats::Image slope(int w, int h) {
    formats::Image m{w, h, std::vector<uint32_t>(size_t(w * h))};
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const uint32_t a = x < w / 8 ? 0 : x < w / 2 ? uint32_t(255 * (x - w / 8) / (w / 2 - w / 8)) : 255;
            m.rgba[size_t(y * w + x)] = a ? uint32_t(200 - 100 * x / w) | uint32_t(80 + 90 * y / h) << 8 | uint32_t(120 + 60 * x / w) << 16 | a << 24 : 0;
        }
    return m;
}
uint32_t pixel(const formats::BlockPicture& p, int level, int x, int y) {
    const std::byte* at = p.levels.get();
    int w = p.width, h = p.height;
    for (; level--; w = std::max(1, w / 2), h = std::max(1, h / 2)) at += size_t((w + 3) / 4) * size_t((h + 3) / 4) * 16;
    uint32_t px[16];
    formats::decode_bc7_block(at + size_t(y / 4 * ((w + 3) / 4) + x / 4) * 16, px);
    return px[y % 4 * 4 + x % 4];
}
} // namespace

TEST(EncodeBc7, ASlopeStaysSmoothAndClearStaysClear) {
    const formats::Image m = slope(83, 45);
    const formats::BlockPicture p = art::encode_blocks(m);
    ASSERT_EQ(p.size, formats::blocks_size(83, 45));
    const art::Difference d = art::compare(m, p);
    EXPECT_GT(d.psnr, 46);
    EXPECT_LT(d.worst_block, 3);
    for (int y = 0; y < 45; ++y) {
        EXPECT_EQ(pixel(p, 0, 2, y), 0u);
        EXPECT_EQ(pixel(p, 0, 70, y) >> 24, 255u);
    }
}
TEST(EncodeBc7, SmallerLevelsAreMeansOfPremultipliedColours) {
    // White beside clear with a leftover of red, which must not be seen.
    formats::Image m{32, 32, std::vector<uint32_t>(1024)};
    for (size_t i = 0; i < 1024; ++i) m.rgba[i] = i % 2 ? 0xffffffffu : 0x000000ffu;
    const formats::BlockPicture p = art::encode_blocks(m);
    for (int level = 1; level < 6; ++level)
        for (int c = 0; c < 32; c += 8) EXPECT_NEAR(double(pixel(p, level, 0, 0) >> c & 255), 127.5, 1) << level;
    // An odd size keeps its mean, too.
    formats::Image odd{5, 3, std::vector<uint32_t>(15, 0xff000000u)};
    for (size_t i = 0; i < 15; i += 5) odd.rgba[i] = 0xffffffffu;
    EXPECT_NEAR(double(pixel(art::encode_blocks(odd), 2, 0, 0) & 255), 51, 1);
}
TEST(EncodeBc1, AnOpaqueSlopeStaysClose) {
    formats::Image m = slope(83, 45);
    for (uint32_t& p : m.rgba) p |= 0xff000000u;
    const formats::BlockPicture p = art::encode_blocks(m, BlockFormat::Bc1);
    ASSERT_EQ(p.size, formats::blocks_size(83, 45, BlockFormat::Bc1));
    const formats::Image back = formats::decode_blocks(p);
    for (const uint32_t v : back.rgba) EXPECT_EQ(v >> 24, 255u);
    EXPECT_GT(art::compare(m, p).psnr, 34);
}
TEST(EncodeBc7, ADamagedPictureIsNoticed) {
    const formats::Image m = slope(64, 64);
    const formats::BlockPicture p = art::encode_blocks(m);
    std::copy_n(p.levels.get(), 16, p.levels.get() + 100 * 16);
    EXPECT_GT(art::compare(m, p).worst_block, 20);
    EXPECT_LT(art::compare(m, p).psnr, 40);
}
