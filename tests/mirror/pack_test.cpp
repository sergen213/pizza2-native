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
formats::BlockPicture blocks(int w, int h, uint32_t left, uint32_t right) {
    formats::BlockPicture p{w, h, formats::blocks_size(w, h), {}};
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
// The streets of a city. The largest level of their art, 128x64, has a colour of its own.
constexpr int GW = 64, GH = 32, VW = 80, VH = 48; // and the view of them
constexpr uint16_t kFine = 0x851f, kCoarse = 0x2b1f;
constexpr uint32_t kCity = 0x5000, kIso = 0x6000;
constexpr uint16_t kStreet = 0x7bef, kDark = 0x39e7;
ImagePtr streets() { auto m = picture(GW, GH, kStreet); m->palette[1] = kDark; return m; }
// A house of that city, 48 pixels wide in the pack, and a restaurant that somebody built there, 40 pixels wide.
constexpr uint16_t kHouse = 0x0841, kRestaurant = 0x1082;
ImagePtr house() { return picture(12, 12, kHouse); }
ImagePtr restaurant() { return picture(10, 10, kRestaurant); }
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
            EXPECT_TRUE(formats::write_blocks(dir / name, blocks(1024, 1024, page_art(i), page_art(i)), 1, error)) << error;
            add(hash_of(picture(W, H, page_color(i))), name);
            pages += std::format(R"({}"{}")", i ? "," : "", name);
        }
        std::filesystem::resize_file(dir / std::format("page{}.bc7", kPages), 60);
        formats::write_blocks(dir / "sides.bc7", blocks(16, 8, kLeft, kRight), 1, error);
        formats::write_blocks(dir / "clear.bc7", blocks(16, 16, 0x81211141u, 0x81211141u), 1, error);
        formats::write_blocks(dir / "colour.bc7", blocks(8, 8, 0xff412101u, 0xff412101u), 1, error);
        std::ofstream(dir / "broken.bc7") << "PC2-BC7\n and then something else";
        formats::write_png(dir / "kept.png", formats::Image{8, 8, std::vector<uint32_t>(64, 0xff00ffffu)}, error);
        add(hash_of(two_sides()), "sides.bc7");
        add(hash_of(half_clear()), "clear.bc7");
        add(hash_of(kept_as_png()), "kept.png");
        add(hash_of(broken()), "broken.bc7");
        auto plain = coloured(0);
        decode(*plain);
        add(plain->plain_hash, "colour.bc7");
        formats::BlockPicture ground{GW * 2, GH * 2, formats::blocks_size(GW * 2, GH * 2, BlockFormat::Bc1), {}, BlockFormat::Bc1};
        ground.levels = std::make_shared<std::byte[]>(ground.size);
        for (size_t i = 0; i < ground.size / 8; ++i) for (const size_t end : {0, 2}) std::memcpy(&ground.levels[i * 8 + end], i < size_t(GW * GH) / 4 ? &kFine : &kCoarse, 2);
        formats::write_blocks(dir / "ground.bc1", ground, 1, error);
        formats::write_blocks(dir / "house.bc7", blocks(48, 48, kLeft, kRight), 1, error);
        formats::write_blocks(dir / "restaurant.bc7", blocks(40, 40, kLeft, kRight), 1, error);
        images += std::format(R"(,"{:016x}":{{"file":"house.bc7","object":true}},"{:016x}":{{"file":"restaurant.bc7","object":true}})", hash_of(house()), hash_of(restaurant()));
        std::ofstream(dir / "index.json") << std::format(R"({{"schema":1,"images":{{{}}},"grounds":{{"{:016x}":{{"file":"ground.bc1"}}}},"towns":{{"{:016x}":["{:016x}"]}},"pages":[{}]}})",
            images, hash_of(streets()), hash_of(streets()), hash_of(house()), pages);
        Options o;
        o.art_dir = dir;
        start_replay(o);
    }
    static void TearDownTestSuite() { std::filesystem::remove_all(dir); }
    static constexpr size_t kAhead = 4; // pictures that are no pages, do not stand in a town, and can be read

    template <class F> static bool wait(F&& f) {
        for (int i = 0; i < 2000; ++i) { if (f()) return true; std::this_thread::sleep_for(std::chrono::milliseconds(2)); }
        return false;
    }
    static void publish(std::vector<Cmd> cmds, const std::vector<uint16_t>& px, int w = W, int h = H) {
        const uint64_t before = recorder_stats().frames;
        submit(UiBatch{kFrame, w, h, std::move(cmds), px, {}, full_redraws()});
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
    // One picture of a town: only streets, with a shadow of 8x8 pixels once `baked` has come.
    static void show_town(std::vector<GroundUpdate> updates, bool opens, bool shadow, const ImagePtr& object = {}) {
        IsoBatch b;
        b.canvas = kIso; b.opens = opens; b.w = VW; b.h = VH;
        b.ground = std::move(updates);
        b.color.assign(size_t(VW * VH), 0);
        b.light.assign(size_t(VW * VH), 0xff);
        draw_fill({b.color.data(), VW, VH, VW}, {0, 0, GW, GH}, kStreet);
        if (shadow) draw_fill({b.color.data(), VW, VH, VW}, {0, 0, 8, 8}, kDark);
        Cmd c;
        c.op = Cmd::Ground; c.source = kCity;
        b.cmds.push_back(c);
        if (object) {
            b.cmds.push_back(draw(0, object, 30, 10));
            auto seen = std::make_shared<Image>(*object);
            decode(*seen);
            draw_image({b.color.data(), VW, VH, VW}, *seen, 30, 10, {0, 0, VW, VH});
        }
        const auto screen = b.color;
        submit(std::move(b));
        Cmd show = canvas(kFrame, kIso, 0, 0, VW, VH, -1);
        show.pixels = std::make_shared<Pixels>(VW, VH, screen);
        const uint64_t wrong = recorder_stats().fallbacks;
        publish({std::move(show)}, screen, VW, VH);
        EXPECT_EQ(recorder_stats().fallbacks, wrong);
    }
    static uint32_t times(uint32_t color, uint32_t factor) { uint32_t out = 0xff000000u; for (int c = 0; c < 24; c += 8) out |= (color >> c & 255) * factor / 255 << c; return out; }
    static void near(uint32_t a, uint32_t b) { for (int c = 0; c < 32; c += 8) EXPECT_NEAR(double(a >> c & 255), double(b >> c & 255), 2) << std::hex << a << ' ' << b; }
};
} // namespace

TEST_F(Pack, APageGivenBackComesAgainCompleteWithoutItsOldLook) {
    for (const bool takes_blocks : {true, false}) {
        SCOPED_TRACE(takes_blocks);
        SoftCanvas c;
        c.has_blocks = takes_blocks;
        Player p(c, 1);
        attach(1, false, kBudget * 4, true, {{takes_blocks, takes_blocks}});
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
    c.has_blocks = true;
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
    c.has_blocks = true;
    Player p(c, 1);
    attach(1, false, kBudget * 4, true, {{true, true}});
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
        c.has_blocks = takes_blocks;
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
    c.has_blocks = true;
    Player p(c, 2);
    const auto turned = art_of(c, p, mirrored(), rgba_565(0x001f));
    EXPECT_EQ(turned[0], kRight);
    EXPECT_EQ(turned[15], kLeft);
    const auto other = art_of(c, p, coloured(3), rgba_565(0x2a8f)); // the old blue, red and green
    EXPECT_EQ(other[0], 0xff210141u);
}
TEST_F(Pack, ABrokenFileLeavesTheOriginal) {
    SoftCanvas c;
    c.has_blocks = true;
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
// The town is not seen before its ground is there, the shadows lie on the new picture as on the old one, and the card gets it back with the city.
TEST_F(Pack, TheGroundOfACityComesWithItAndGoesWithIt) {
    struct Card { bool takes_blocks; int side; uint16_t color; int width; };
    for (const Card& card : {Card{true, 16384, kFine, 128}, Card{true, 64, kCoarse, 64}, Card{false, 16384, kFine, 128},
                             Card{false, 100, kCoarse, 64}}) {
        SCOPED_TRACE(std::format("blocks {} side {}", card.takes_blocks, card.side));
        SoftCanvas c;
        c.has_blocks = card.takes_blocks;
        Player p(c, 1);
        attach(1, false, kTextureBudget, false, {{card.takes_blocks, card.takes_blocks}, card.side});
        publish({fill(kFrame, {0, 0, VW, VH}, 0x07e0)}, std::vector<uint16_t>(size_t(VW * VH), 0x07e0), VW, VH);
        ASSERT_TRUE(wait([&] { return corner(c, p) == rgba_565(0x07e0); }));
        const size_t before = c.textures.size();
        GroundUpdate city, shadow;
        city.picture = shadow.picture = kCity;
        city.base = streets();
        shadow.w = shadow.h = 8;
        shadow.index.assign(64, 1);
        shadow.shade.assign(64, 127);
        const auto pixel = [&](int x, int y) { const LayerId l = p.update(); return l ? c.layers.at(l).px[size_t(y * VW + x)] : 0; };
        show_town({city}, true, false);
        const uint32_t seen = times(rgba_565(card.color), 247);
        ASSERT_TRUE(wait([&] {
            show_town({}, false, false);
            const uint32_t now = pixel(20, 20);
            EXPECT_TRUE(now == rgba_565(0x07e0) || now == seen) << std::hex << now;
            return now == seen;
        }));
        show_town({shadow}, false, true);
        EXPECT_TRUE(wait([&] { return pixel(2, 2) != seen; }));
        near(pixel(2, 2), times(seen, 127));
        EXPECT_EQ(pixel(10, 2), seen);
        EXPECT_EQ(c.compressed, card.takes_blocks);
        EXPECT_EQ(std::ranges::count_if(c.textures, [&](const auto& t) { return t.second.w == card.width && t.second.format == PixelFormat::RGBA8; }), 1);
        EXPECT_EQ(c.textures.size(), before + 2);   // the art and the shadows
        GroundUpdate gone;
        gone.picture = kCity; gone.drop = true;
        IsoBatch b;
        b.canvas = kIso; b.w = VW; b.h = VH; b.color.assign(size_t(VW * VH), 0); b.light.assign(size_t(VW * VH), 0xff);
        b.ground.push_back(gone);
        submit(std::move(b));
        publish({fill(kFrame, {0, 0, VW, VH}, 0)}, std::vector<uint16_t>(size_t(VW * VH)), VW, VH);
        EXPECT_TRUE(wait([&] { p.update(); return c.textures.size() == before; })) << c.textures.size();
    }
}
// Whoever loaded a game and minimized the window found the old streets when he came back, and those of the city before stayed on the card.
TEST_F(Pack, ACityThatOpensWhileNobodyLooksHasItsGroundLater) {
    SoftCanvas c;
    c.has_blocks = true;
    Player p(c, 1);
    attach(1, false, kTextureBudget, false, {{true, true}, 16384});
    const std::vector<uint16_t> black(size_t(VW * VH));
    const auto nobody_looks = [&] { for (int i = 0; i < 100; ++i) publish({fill(kFrame, {0, 0, VW, VH}, 0)}, black, VW, VH); };
    const auto grounds = [&] { return std::ranges::count_if(c.textures, [](const auto& t) { return t.second.w == GW * 2; }); };
    const auto comes = [&] {
        return wait([&] {
            show_town({}, false, false);
            const LayerId l = p.update();
            return l && c.layers.at(l).px[size_t(20 * VW + 20)] == times(rgba_565(kFine), 247);
        });
    };
    publish({fill(kFrame, {0, 0, VW, VH}, 0)}, black, VW, VH);
    ASSERT_TRUE(wait([&] { return p.update() != 0; }));
    for (int round = 0; round < 2; ++round) {               // the second time another city was open before
        SCOPED_TRACE(round);
        nobody_looks();
        GroundUpdate gone, city;
        gone.picture = city.picture = kCity;
        gone.drop = true;
        city.base = streets();
        show_town({gone, city}, true, false);
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        EXPECT_TRUE(comes()) << "the original streets are seen";
        EXPECT_EQ(grounds(), 1);
    }
    GroundUpdate gone;                                      // the replay lives on in the next test
    gone.picture = kCity;
    gone.drop = true;
    IsoBatch b;
    b.canvas = kIso; b.w = VW; b.h = VH; b.color.assign(size_t(VW * VH), 0); b.light.assign(size_t(VW * VH), 0xff);
    b.ground.push_back(gone);
    submit(std::move(b));
    publish({fill(kFrame, {0, 0, VW, VH}, 0)}, black, VW, VH);
    EXPECT_TRUE(wait([&] { p.update(); return grounds() == 0; }));
}
// What stands in a city comes with it, before it is seen. What somebody built there comes when it is seen, and goes when another city opens.
TEST_F(Pack, WhatStandsInACityComesWithIt) {
    SoftCanvas c;
    c.has_blocks = true;
    Player p(c, 1);
    const auto there = [&](int width) { p.update(); return std::ranges::any_of(c.textures, [&](const auto& t) { return t.second.w == width; }); };
    const auto open = [&] {
        GroundUpdate city;
        city.picture = kCity;
        city.base = streets();
        show_town({city}, true, false);
        return wait([&] { show_town({}, false, false); return there(48); });
    };
    publish({fill(kFrame, {0, 0, VW, VH}, 0)}, std::vector<uint16_t>(size_t(VW * VH)), VW, VH);
    ASSERT_TRUE(wait([&] { p.update(); return c.textures.size() >= kAhead; }));
    EXPECT_FALSE(there(48));
    ASSERT_TRUE(open());
    EXPECT_FALSE(there(40));
    EXPECT_TRUE(wait([&] { show_town({}, false, false, restaurant()); return there(40); }));
    EXPECT_TRUE(wait([&] {
        show_town({}, false, false, restaurant());
        const LayerId l = p.update();
        return l && c.layers.at(l).px[size_t(12 * VW + 31)] == times(kLeft, 247);  // in the full light of the town
    }));
    ASSERT_TRUE(open());
    EXPECT_TRUE(wait([&] { return !there(40); }));
}
