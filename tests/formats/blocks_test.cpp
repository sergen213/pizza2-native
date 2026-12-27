#include <gtest/gtest.h>
#include <unistd.h>
#include <cstring>
#include <fstream>
#include "formats/blocks.h"

using namespace pc2::formats;
using pc2::BlockFormat;
namespace fs = std::filesystem;
namespace {
struct BlocksFile : testing::Test {
    fs::path file = fs::temp_directory_path() / ("pc2-bc7-" + std::to_string(getpid()) + testing::UnitTest::GetInstance()->current_test_info()->name());
    void TearDown() override { fs::remove(file); }
    std::string error;
    void put(const std::string& data) { std::ofstream(file, std::ios::binary).write(data.data(), std::streamsize(data.size())); }
    std::string get() { std::ifstream in(file, std::ios::binary); return {std::istreambuf_iterator<char>(in), {}}; }
    static BlockPicture picture(int w, int h) {
        BlockPicture p{w, h, blocks_size(w, h), {}};
        p.levels = std::make_shared<std::byte[]>(p.size);
        for (size_t i = 0; i < p.size; ++i) p.levels[i] = std::byte(i * 7 + i / 16);
        return p;
    }
};
} // namespace

// 4096 pseudo-random blocks of each mode. The sums are of the pixels that the decoder of Pillow 11 makes of the same blocks.
TEST(Bc7Block, EveryModeDecodesLikeAnotherDecoder) {
    constexpr uint64_t kSums[8] = {0x0d5c020e770e9c7c, 0xacb6f6ca6f741e09, 0xcdd083f38aeafa44, 0xf93b961c626de688, 0xa008424aa70496df, 0x17a2f19670d5677f, 0xacfee145a23d2140, 0x4bced5c2470337bb};
    for (int mode = 0; mode < 8; ++mode) {
        uint64_t x = uint64_t(mode) + 1, sum = 0xcbf29ce484222325;
        const auto random = [&] { x ^= x << 13; x ^= x >> 7; return x ^= x << 17; };
        for (int i = 0; i < 4096; ++i) {
            uint64_t half[2];
            half[0] = random(); half[1] = random();
            half[0] = (half[0] & ~((2ull << mode) - 1)) | 1ull << mode;
            uint32_t px[16];
            decode_bc7_block(reinterpret_cast<const std::byte*>(half), px);
            for (const uint32_t p : px) for (int b = 0; b < 32; b += 8) sum = (sum ^ (p >> b & 255)) * 0x100000001b3;
        }
        EXPECT_EQ(sum, kSums[mode]) << "mode " << mode;
    }
    uint32_t px[16];
    std::fill_n(px, 16, 1u);
    constexpr std::byte none[16]{};
    decode_bc7_block(none, px); // reserved
    for (const uint32_t p : px) EXPECT_EQ(p, 0u);
}
TEST_F(BlocksFile, ComesBackAsItWasWritten) {
    EXPECT_EQ(blocks_size(1, 1), 16u);
    EXPECT_EQ(blocks_size(5, 9), 16u * (2 * 3 + 1 + 1 + 1));   // 5x9, 2x4, 1x2, 1x1
    const BlockPicture p = picture(37, 21);
    ASSERT_TRUE(write_blocks(file, p, 3, error)) << error;
    BlockPicture back;
    ASSERT_TRUE(read_blocks(file, back, error)) << error;
    EXPECT_EQ(back.width, 37);
    EXPECT_EQ(back.height, 21);
    ASSERT_EQ(back.size, p.size);
    EXPECT_FALSE(std::memcmp(back.levels.get(), p.levels.get(), p.size));
    const Image image = decode_blocks(back);
    EXPECT_EQ(image.width, 37);
    EXPECT_EQ(image.height, 21);
    EXPECT_EQ(image.rgba.size(), size_t(37 * 21));
}
TEST(Bc1Block, HasTwoOrThreeColoursBetweenItsEnds) {
    // Red 31 and blue 31, indices 0, 1, 2, 3 in the first row; in the other order the third colour is the mean and the fourth black.
    constexpr uint8_t four[8] = {0x00, 0xf8, 0x1f, 0x00, 0xe4}, three[8] = {0x1f, 0x00, 0x00, 0xf8, 0xe4};
    uint32_t px[16];
    decode_bc1_block(reinterpret_cast<const std::byte*>(four), px);
    EXPECT_EQ(px[0], 0xff0000ffu); EXPECT_EQ(px[1], 0xffff0000u); EXPECT_EQ(px[2], 0xff5500aau); EXPECT_EQ(px[3], 0xffaa0055u); EXPECT_EQ(px[4], px[0]);
    decode_bc1_block(reinterpret_cast<const std::byte*>(three), px);
    EXPECT_EQ(px[0], 0xffff0000u); EXPECT_EQ(px[1], 0xff0000ffu); EXPECT_EQ(px[2], 0xff800080u); EXPECT_EQ(px[3], 0xff000000u);
}
TEST_F(BlocksFile, Bc1ComesBackAsWell) {
    BlockPicture p{37, 21, blocks_size(37, 21, BlockFormat::Bc1), {}, BlockFormat::Bc1}, back;
    EXPECT_EQ(p.size * 2, blocks_size(37, 21));
    p.levels = std::make_shared<std::byte[]>(p.size);
    for (size_t i = 0; i < p.size; ++i) p.levels[i] = std::byte(i * 5);
    ASSERT_TRUE(write_blocks(file, p, 3, error)) << error;
    ASSERT_TRUE(read_blocks(file, back, error)) << error;
    EXPECT_EQ(back.format, BlockFormat::Bc1);
    ASSERT_EQ(back.size, p.size);
    EXPECT_FALSE(std::memcmp(back.levels.get(), p.levels.get(), p.size));
}
TEST_F(BlocksFile, ItsLargestLevelsCanBeLeftOut) {
    const BlockPicture p = picture(37, 21);
    BlockPicture small = p;
    leave_out_levels(small, 37);
    EXPECT_EQ(small.size, p.size);
    leave_out_levels(small, 17);                            // 18x10 is still too wide
    EXPECT_EQ(small.width, 9);
    EXPECT_EQ(small.height, 5);
    EXPECT_EQ(small.size, blocks_size(9, 5));
    EXPECT_EQ(small.levels.get() + small.size, p.levels.get() + p.size);
}
TEST_F(BlocksFile, RefusesBrokenShortAndUnknownFiles) {
    ASSERT_TRUE(write_blocks(file, picture(64, 64), 3, error)) << error;
    const std::string good = get();
    const auto refused = [&](const std::string& data) {
        put(data);
        BlockPicture out;
        error.clear();
        const bool read = read_blocks(file, out, error);
        EXPECT_EQ(read, !error.empty() ? false : true);
        EXPECT_EQ(out.size != 0, read);
        return !read;
    };
    ASSERT_FALSE(refused(good));
    for (size_t n = 0; n < good.size(); n += 1 + good.size() / 97) EXPECT_TRUE(refused(good.substr(0, n))) << n;
    const BlockPicture original = picture(64, 64);
    int harmless = 0;
    for (size_t n = 0; n < good.size(); n += 1 + good.size() / 97) { // zstd has a few bits that mean nothing: then the picture is the same
        std::string s = good;
        s[n] = char(s[n] ^ 0x10);
        if (refused(s)) continue;
        BlockPicture out;
        ASSERT_TRUE(read_blocks(file, out, error));
        EXPECT_FALSE(std::memcmp(out.levels.get(), original.levels.get(), original.size)) << n;
        ++harmless;
    }
    EXPECT_LT(harmless, 5);
    const auto with_size = [&](uint32_t w, uint32_t h) { std::string s = good; std::memcpy(&s[8], &w, 4); std::memcpy(&s[12], &h, 4); return s; };
    EXPECT_TRUE(refused(with_size(0, 64)));
    EXPECT_TRUE(refused(with_size(0xffffffff, 0xffffffff)));
    EXPECT_TRUE(refused(with_size(16384, 16384)));
    EXPECT_TRUE(refused(with_size(64, 68)));
    EXPECT_TRUE(refused("\x89PNG\r\n\x1a\n and more than sixteen bytes"));
    EXPECT_TRUE(refused(good + "more"));
    fs::remove(file);
    BlockPicture out;
    EXPECT_FALSE(read_blocks(file, out, error));
}
