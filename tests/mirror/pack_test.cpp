// A finished pack (.bc7, with a list of its pages) in the replay and the player.
#include <gtest/gtest.h>
#include <unistd.h>
#include <fstream>
#include <thread>
#include "formats/png.h"
#include "soft_canvas.h"

using namespace pc2;
using namespace pc2::mirror;
namespace {
constexpr uint32_t kFrame = 0x1000;
constexpr int W = 800, H = 600, kPages = 6;
constexpr size_t kPageArt = 1398128;            // 1024x1024 in blocks with all levels
constexpr size_t kBudget = kPageArt * 12;       // a quarter is for pages: three of them

// One block of a single colour; all four bytes odd, because they share their lowest bit.
void solid(std::byte* to, uint32_t rgba) {
    unsigned __int128 v = 0x40;
    for (int c = 0; c < 4; ++c) for (int end = 0; end < 2; ++end) v |= static_cast<unsigned __int128>(rgba >> (8 * c + 1) & 127) << (7 + 14 * c + 7 * end);
    v |= static_cast<unsigned __int128>(3) << 63;
    std::memcpy(to, &v, 16);
}
formats::Bc7 blocks(int w, int h, uint32_t left, uint32_t right) {
    formats::Bc7 p{w, h, formats::bc7_size(w, h), {}};
    p.levels = std::make_shared<std::byte[]>(p.size);
    for (size_t i = 0; i < p.size / 16; ++i) solid(&p.levels[i * 16], int(i) % (w / 4) < w / 8 ? left : right);
    return p;
}
uint16_t page_color(int i) { return uint16_t((i + 1) << 11); }
uint32_t page_art(int i) { return 0xff21f301u + uint32_t(i) * 0x20; }
constexpr uint32_t kLeft = 0xff0b0d0fu, kRight = 0xff818385u;

ImagePtr thing(int w, int h, uint16_t left, uint16_t right) {
    auto m = picture(w, h, left);
    for (int i = 0; i < w * h; ++i) if (i % w >= w / 2) std::memcpy(&m->bytes[size_t(i) * 2], &right, 2);
    return m;
}
ImagePtr two_sides() { return thing(8, 4, 0xf800, 0x001f); }
ImagePtr mirrored() { auto m = thing(8, 4, 0x001f, 0xf800); m->upright = two_sides(); return m; }
ImagePtr kept_as_png() { return picture(4, 4, 0x1234); }
ImagePtr half_clear() { return picture(4, 4, 0x4321); }
ImagePtr broken() { return picture(4, 4, 0x3333); }
// Eight-bit pictures with a palette that the game changes, as faces and clothes.
ImagePtr coloured(int variant) {
    auto m = std::make_shared<Image>();
    m->w = m->h = 4; m->bpp = 8; m->palette_565 = true;
    m->bytes.assign(16, 5);
    m->bgr.assign(768, 0);
    m->bgr[15] = 40; m->bgr[16] = 80; m->bgr[17] = 120;
    m->palette[5] = 0x2a8f;
    m->recolour = variant;
    return m;
}
uint64_t hash_of(ImagePtr m) { decode(*m); return m->hash; }

struct Pack : testing::Test {
    static inline std::filesystem::path dir;
    static void SetUpTestSuite() {
        dir = std::filesystem::temp_directory_path() / ("pc2-pack-" + std::to_string(getpid()));
        std::filesystem::create_directories(dir);
        std::string error, images, pages;
        const auto add = [&](uint64_t hash, const std::string& file) { images += std::format(R"({}"{:016x}":{{"file":"{}"}})", images.empty() ? "" : ",", hash, file); };
        for (int i = 0; i <= kPages; ++i) { // the last one is damaged
            const std::string name = std::format("page{}.bc7", i);
            EXPECT_TRUE(formats::write_bc7(dir / name, blocks(1024, 1024, page_art(i), page_art(i)), 1, error)) << error;
            add(hash_of(picture(W, H, page_color(i))), name);
            pages += std::format(R"({}"{}")", i ? "," : "", name);
        }
        std::filesystem::resize_file(dir / std::format("page{}.bc7", kPages), 60);
        formats::write_bc7(dir / "sides.bc7", blocks(16, 8, kLeft, kRight), 1, error);
        formats::write_bc7(dir / "clear.bc7", blocks(16, 16, 0x81211141u, 0x81211141u), 1, error);
        formats::write_bc7(dir / "colour.bc7", blocks(8, 8, 0xff412101u, 0xff412101u), 1, error);
        std::ofstream(dir / "broken.bc7") << "PC2-BC7\n and then something else";
        formats::write_png(dir / "kept.png", formats::Image{8, 8, std::vector<uint32_t>(64, 0xff00ffffu)}, error);
        add(hash_of(two_sides()), "sides.bc7");
        add(hash_of(half_clear()), "clear.bc7");
        add(hash_of(kept_as_png()), "kept.png");
        add(hash_of(broken()), "broken.bc7");
        auto plain = coloured(0);
        decode(*plain);
        add(plain->plain_hash, "colour.bc7");
        std::ofstream(dir / "index.json") << std::format(R"({{"schema":1,"images":{{{}}},"pages":[{}]}})", images, pages);
        Options o;
        o.art_dir = dir;
        start_replay(o);
    }
    static void TearDownTestSuite() { std::filesystem::remove_all(dir); }
    static constexpr size_t kAhead = 4; // pictures that are no pages and can be read

    template <class F> static bool wait(F&& f) {
        for (int i = 0; i < 2000; ++i) { if (f()) return true; std::this_thread::sleep_for(std::chrono::milliseconds(2)); }
        return false;
    }
    static void publish(std::vector<Cmd> cmds, const std::vector<uint16_t>& px) {
        const uint64_t before = recorder_stats().frames;
        submit(UiBatch{kFrame, W, H, std::move(cmds), px});
        wait([&] { return recorder_stats().frames > before; });
    }
    static void turn_to(int page) { publish({draw(kFrame, picture(W, H, page_color(page)), 0, 0)}, std::vector<uint16_t>(size_t(W * H), page_color(page))); }
    static uint32_t corner(SoftCanvas& c, Player& p) { const LayerId l = p.update(); return l ? c.layers.at(l).px[0] : 0; }
    static size_t page_count(const SoftCanvas& c) { return size_t(std::ranges::count_if(c.textures, [](const auto& t) { return t.second.w == 1024; })); }
    // The left upper pixels of one image drawn on black, once its art is there.
    static std::vector<uint32_t> art_of(SoftCanvas& c, Player& p, const ImagePtr& m, uint32_t original) {
        std::vector<uint32_t> px;
        EXPECT_TRUE(wait([&] {
            auto copy = std::make_shared<Image>(*m);
            std::vector<uint16_t> screen(size_t(W * H));
            auto seen = std::make_shared<Image>(*m);
            decode(*seen);
            draw_image({screen.data(), W, H, W}, *seen, 0, 0, {0, 0, W, H});
            publish({fill(kFrame, {0, 0, W, H}, 0), draw(kFrame, copy, 0, 0)}, screen);
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            const LayerId l = p.update();
            if (!l) return false;
            px = c.layers.at(l).px;
            return px[0] != original;
        }));
        return px;
    }
    static void near(uint32_t a, uint32_t b) { for (int c = 0; c < 32; c += 8) EXPECT_NEAR(double(a >> c & 255), double(b >> c & 255), 2) << std::hex << a << ' ' << b; }
};
} // namespace

TEST_F(Pack, APageGivenBackComesAgainCompleteWithoutItsOldLook) {
    for (const bool takes_blocks : {true, false}) {
        SCOPED_TRACE(takes_blocks);
        SoftCanvas c;
        c.takes_blocks = takes_blocks;
        Player p(c, 1);
        attach(1, false, kBudget * 4, true, takes_blocks);
        uint32_t before = 0;
        for (int round = 0; round < 2; ++round)
            for (int page = 0; page < kPages; ++page) {
                const int created = c.created;
                EXPECT_TRUE(wait([&] {
                    turn_to(page);
                    const uint32_t seen = corner(c, p);
                    if (seen == page_art(page)) return true;
                    if (before) { EXPECT_EQ(seen, before) << "page " << page << " is seen without its art"; }
                    return false;
                })) << page;
                before = page_art(page);
                if (round) { EXPECT_GT(c.created, created) << "page " << page << " was still there"; }
                EXPECT_LE(page_count(c), 4u);       // three, and one that has just come
            }
        // One of the last is still there.
        turn_to(kPages - 2);
        EXPECT_EQ(corner(c, p), page_art(kPages - 2));
        EXPECT_EQ(c.compressed > 0, takes_blocks);
    }
}
TEST_F(Pack, OnlyWhatIsNoPageIsLoadedAhead) {
    SoftCanvas c;
    c.takes_blocks = true;
    Player p(c, 1);
    publish({fill(kFrame, {0, 0, W, H}, 0)}, std::vector<uint16_t>(size_t(W * H)));
    ASSERT_TRUE(wait([&] { p.update(); return c.textures.size() >= kAhead; }));
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    p.update();
    EXPECT_EQ(c.textures.size(), kAhead);
    EXPECT_EQ(page_count(c), 0u);
    EXPECT_EQ(c.compressed, int(kAhead) - 1);       // one is a PNG file
}
TEST_F(Pack, SmallPicturesStayWhenPagesCome) {
    SoftCanvas c;
    c.takes_blocks = true;
    Player p(c, 1);
    attach(1, false, kBudget * 4, true, true);
    ASSERT_TRUE(wait([&] { p.update(); return c.textures.size() >= kAhead; }));
    for (int page = 0; page < kPages; ++page) EXPECT_TRUE(wait([&] { turn_to(page); return corner(c, p) == page_art(page); }));
    size_t small = 0;
    for (const auto& [t, plane] : c.textures) small += plane.w <= 16;
    EXPECT_EQ(small, kAhead);
}
TEST_F(Pack, ACanvasWithoutBc7ShowsTheSamePicture) {
    std::vector<uint32_t> seen[2];
    for (const bool takes_blocks : {true, false}) {
        SoftCanvas c;
        c.takes_blocks = takes_blocks;
        Player p(c, 2);
        for (const ImagePtr& m : {two_sides(), half_clear(), kept_as_png()}) {
            auto original = std::make_shared<Image>(*m);
            decode(*original);
            const auto px = art_of(c, p, m, rgba_565(original->px[0]));
            seen[takes_blocks].insert(seen[takes_blocks].end(), px.begin(), px.begin() + 16);
        }
        EXPECT_EQ(c.compressed > 0, takes_blocks);
    }
    EXPECT_EQ(seen[0], seen[1]);
    EXPECT_EQ(seen[0][0], kLeft);
    EXPECT_EQ(seen[0][15], kRight);
    near(seen[0][16], 0xff211141u);                 // on black this is the premultiplied colour
    EXPECT_EQ(seen[0][32], 0xff00ffffu);
}
TEST_F(Pack, TurnedAndRecolouredPicturesGetTheirPixels) {
    SoftCanvas c;
    c.takes_blocks = true;
    Player p(c, 2);
    const auto turned = art_of(c, p, mirrored(), rgba_565(0x001f));
    EXPECT_EQ(turned[0], kRight);
    EXPECT_EQ(turned[15], kLeft);
    const auto other = art_of(c, p, coloured(3), rgba_565(0x2a8f)); // the old blue, red and green
    EXPECT_EQ(other[0], 0xff210141u);
}
TEST_F(Pack, ABrokenFileLeavesTheOriginal) {
    SoftCanvas c;
    c.takes_blocks = true;
    Player p(c, 1);
    turn_to(0);
    ASSERT_TRUE(wait([&] { turn_to(0); return corner(c, p) == page_art(0); }));
    EXPECT_TRUE(wait([&] { turn_to(kPages); return corner(c, p) == rgba_565(page_color(kPages)); }));
    std::vector<uint16_t> screen(size_t(W * H));
    draw_fill({screen.data(), W, H, W}, {0, 0, 4, 4}, 0x3333);
    EXPECT_TRUE(wait([&] { publish({fill(kFrame, {0, 0, W, H}, 0), draw(kFrame, broken(), 0, 0)}, screen); return corner(c, p) == rgba_565(0x3333); }));
}
// A picture on the pointer needs a second layer as large as the screen.
TEST_F(Pack, TheLayerForAPictureOnThePointerGoesWithIt) {
    SoftCanvas c;
    Player p(c, 1);
    const std::vector<uint16_t> screen(size_t(W * H));
    const auto update = [&] { std::this_thread::sleep_for(std::chrono::milliseconds(20)); const LayerId l = p.update(); return l ? c.layers.at(l).px[size_t(7 * W + 5)] : 0; };
    Cmd on = draw(kFrame, picture(4, 4, 0xf81f), 5, 7), off;
    on.op = Cmd::Cursor;
    off.op = Cmd::CursorOff;
    for (int round = 0; round < 2; ++round) {
        publish({fill(kFrame, {0, 0, W, H}, 0), on}, screen);
        EXPECT_EQ(update(), rgba_565(0xf81f));
        const size_t with = c.layers.size();
        publish({off}, screen);
        EXPECT_EQ(update(), 0xff000000u);
        EXPECT_EQ(c.layers.size(), with - 1);
    }
}
