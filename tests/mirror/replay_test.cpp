// The replay and the player against a small software canvas.
#include <gtest/gtest.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <fstream>
#include <map>
#include <optional>
#include <thread>
#include "formats/png.h"
#include "mirror/internal.h"

using namespace pc2;
using namespace pc2::mirror;
namespace {
constexpr int W = 32, H = 16;
constexpr uint32_t kFrame = 0x1000, kCanvas = 0x2000, kCopy = 0x3000, kIso = 0x4000;
constexpr uint16_t kRed = 0xf800, kGreen = 0x07c0, kBlue = 0x001f;

// Layers at their real scale, point sampling, no filtering.
class SoftCanvas : public Canvas {
public:
    struct Plane { int w = 0, h = 0, scale = 1; PixelFormat format = PixelFormat::RGBA8; std::vector<uint32_t> px; };
    std::map<uint32_t, Plane> textures, layers;
    size_t most_textures = ~size_t(0);
    int refused = 0, created = 0, drawn = 0;
    TextureId create_texture(int w, int h, PixelFormat f, bool) override { if (textures.size() >= most_textures) { ++refused; return 0; } ++created; textures[++next] = {w, h, 1, f, std::vector<uint32_t>(size_t(w * h))}; return next; }
    void update_texture(TextureId t, Rect r, const void* data, size_t stride) override { write(textures.at(t), r, data, stride, textures.at(t).format); }
    void destroy_texture(TextureId t) override { EXPECT_EQ(textures.erase(t), 1u); }
    LayerId create_layer(int w, int h, int scale) override { layers[++next] = {w * scale, h * scale, scale, PixelFormat::RGBA8, std::vector<uint32_t>(size_t(w * h * scale * scale), 0xff000000u)}; return next; }
    void destroy_layer(LayerId l) override { EXPECT_EQ(layers.erase(l), 1u); }
    void upload_layer(LayerId l, Rect r, const void* data, size_t stride, PixelFormat f, bool) override {
        Plane tmp{r.w, r.h, 1, f, std::vector<uint32_t>(size_t(r.w * r.h))}, &p = layers.at(l);
        write(tmp, {0, 0, r.w, r.h}, data, stride, f);
        for (int y = 0; y < r.h * p.scale; ++y) for (int x = 0; x < r.w * p.scale; ++x) p.px[size_t((r.y * p.scale + y) * p.w + r.x * p.scale + x)] = tmp.px[size_t(y / p.scale * r.w + x / p.scale)] | 0xff000000u;
    }
    void copy_layer(LayerId d, int dx, int dy, LayerId s, Rect r) override {
        Plane &to = layers.at(d); const Plane from = layers.at(s);
        for (int y = 0; y < r.h * to.scale; ++y) for (int x = 0; x < r.w * to.scale; ++x) to.px[size_t((dy * to.scale + y) * to.w + dx * to.scale + x)] = from.px.at(size_t((r.y * from.scale + y) * from.w + r.x * from.scale + x));
    }
    void draw(LayerId l, std::span<const SpriteDraw> all) override {
        Plane& p = layers.at(l);
        drawn += int(all.size());
        for (const SpriteDraw& d : all) {
            const Plane* t = d.texture ? &textures.at(d.texture) : nullptr;
            for (int y = 0; y < p.h; ++y) for (int x = 0; x < p.w; ++x) {
                const float gx = (float(x) + 0.5f) / float(p.scale), gy = (float(y) + 0.5f) / float(p.scale);
                if (gx < d.dest.x || gy < d.dest.y || gx >= d.dest.x + d.dest.w || gy >= d.dest.y + d.dest.h) continue;
                if (d.clip.w && (gx < float(d.clip.x) || gy < float(d.clip.y) || gx >= float(d.clip.x + d.clip.w) || gy >= float(d.clip.y + d.clip.h))) continue;
                uint32_t s = d.color;
                if (t) s = mul(t->px[size_t(int(d.source.y + (gy - d.dest.y) / d.dest.h * d.source.h) * t->w + int(d.source.x + (gx - d.dest.x) / d.dest.w * d.source.w))], d.color);
                uint32_t& to = p.px[size_t(y * p.w + x)];
                const uint32_t a = d.blend == Blend::Opaque ? 255 : s >> 24;
                if (d.blend == Blend::Multiply) to = mul(to, s) | 0xff000000u;
                else {
                    uint32_t out = 0xff000000u;
                    for (int c = 0; c < 24; c += 8) out |= ((s >> c & 255) * a + (to >> c & 255) * (255 - a)) / 255 << c;
                    to = out;
                }
            }
        }
    }
    void present(std::span<const PresentQuad>) override {}
    void resize() override {}
    void set_vsync(bool) override {}
    std::vector<uint32_t> read_window(int&, int&) override { return {}; }
    std::vector<uint32_t> read_layer(LayerId l, int& w, int& h) override { w = layers.at(l).w; h = layers.at(l).h; return layers.at(l).px; }
    RendererStats stats() const override { return {}; }
    bool lost() const override { return false; }
private:
    static uint32_t mul(uint32_t a, uint32_t b) { uint32_t o = 0; for (int c = 0; c < 32; c += 8) o |= (a >> c & 255) * (b >> c & 255) / 255 << c; return o; }
    static void write(Plane& p, Rect r, const void* data, size_t stride, PixelFormat f) {
        for (int y = 0; y < r.h; ++y) {
            const auto* row = static_cast<const uint8_t*>(data) + size_t(y) * stride;
            for (int x = 0; x < r.w; ++x) p.px.at(size_t((r.y + y) * p.w + r.x + x)) = f == PixelFormat::RGB565 ? rgba_565(reinterpret_cast<const uint16_t*>(row)[x]) : reinterpret_cast<const uint32_t*>(row)[x];
        }
    }
    uint32_t next = 0;
};

ImagePtr picture(int w, int h, uint16_t color, std::initializer_list<int> holes = {}) {
    auto m = std::make_shared<Image>();
    m->w = w; m->h = h; m->bpp = 16; m->key = 1;
    std::vector<uint16_t> px(size_t(w * h), color);
    for (int i : holes) px[size_t(i)] = 1;
    if (holes.size()) m->flags = formats::kKeyed;
    m->bytes.resize(px.size() * 2);
    std::memcpy(m->bytes.data(), px.data(), m->bytes.size());
    return m;
}
Cmd draw(uint32_t target, ImagePtr m, int x, int y) {
    Cmd c;
    c.op = Cmd::Draw; c.target = target; c.x = x; c.y = y; c.clip = {x, y, x + m->w, y + m->h}; c.image = std::move(m);
    return c;
}
Cmd fill(uint32_t target, Box b, uint16_t color) { Cmd c; c.op = Cmd::Fill; c.target = target; c.clip = b; c.color = color; return c; }
Cmd base(uint32_t target, int w, int h, uint16_t color) { Cmd c; c.op = Cmd::Base; c.target = target; c.w = w; c.h = h; c.color = color; return c; }
Cmd canvas(uint32_t target, uint32_t source, int x, int y, int w, int h, int key) { Cmd c; c.op = Cmd::Surface; c.target = target; c.source = source; c.x = x; c.y = y; c.clip = {x, y, x + w, y + h}; c.key = key; return c; }

constexpr int MW = 800, MH = 600;
uint64_t menu_hash() { static const uint64_t h = [] { auto m = picture(MW, MH, kRed); decode(*m); return m->hash; }(); return h; }
uint64_t page_hash() { auto m = picture(MW, MH, kGreen); decode(*m); return m->hash; }
ImagePtr frames_picture() { return picture(MW, MH, kBlue, {0, 1, 2}); } // drawn over a page, transparent in places
uint64_t frames_hash() { auto m = frames_picture(); decode(*m); return m->hash; }
uint64_t art_hash() { auto m = picture(3, 3, kBlue); decode(*m); return m->hash; }

struct Replay : testing::Test {
    static inline std::filesystem::path dir;
    static inline std::atomic<int> ready = 0;
    static void SetUpTestSuite() {
        dir = std::filesystem::temp_directory_path() / ("pc2-replay-" + std::to_string(getpid()));
        std::filesystem::create_directories(dir);
        std::string error;
        formats::write_png(dir / "hd.png", formats::Image{6, 6, std::vector<uint32_t>(36, 0xff00ffffu)}, error);
        std::ofstream(dir / "index.json") << std::format(R"({{"schema":1,"images":{{"{:016x}":{{"file":"hd.png"}}}},"menus":{{"{:016x}":{{"split":596,"scene":[{{"file":"hd.png","rect":[-100,0,1000,600]}}],"overlay":[{{"file":"hd.png","rect":[536,0,60,600]}}],"replace":{{"{:016x}":"hd.png"}}}},"{:016x}":{{"split":596,"live":true,"scene":[{{"file":"hd.png","rect":[-100,0,1000,600]}}],"replace":{{"{:016x}":"hd.png"}}}}}}}})", art_hash(), menu_hash(), menu_hash(), page_hash(), frames_hash());
        Options o;
        o.art_dir = dir;
        o.on_ready = [] { ++ready; };
        start_replay(o);
    }
    static void TearDownTestSuite() { std::filesystem::remove_all(dir); }

    std::vector<uint16_t> screen = std::vector<uint16_t>(W * H, 0); // what the guest shows
    void guest_fill(Box b, uint16_t c) { draw_fill({screen.data(), W, H, W}, b, c); }
    uint64_t publish(std::vector<Cmd> cmds) { // returns the rectangles that had to be corrected
        const Stats before = recorder_stats();
        submit(UiBatch{kFrame, W, H, std::move(cmds), screen});
        wait([&] { return recorder_stats().frames > before.frames; });
        return recorder_stats().fallbacks - before.fallbacks;
    }
    template <class F> static bool wait(F&& f) {
        for (int i = 0; i < 2000; ++i) { if (f()) return true; std::this_thread::sleep_for(std::chrono::milliseconds(2)); }
        return false;
    }
    static std::vector<uint32_t> shown(SoftCanvas& c, Player& p) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        const LayerId l = p.update();
        int w, h;
        return l ? c.read_layer(l, w, h) : std::vector<uint32_t>{};
    }
    void expect_guest_picture(const std::vector<uint32_t>& px, int scale) {
        ASSERT_EQ(px.size(), size_t(W * H * scale * scale));
        for (int y = 0; y < H * scale; ++y) for (int x = 0; x < W * scale; ++x)
            ASSERT_EQ(px[size_t(y * W * scale + x)], rgba_565(screen[size_t(y / scale * W + x / scale)])) << x << ',' << y;
    }
};
} // namespace

// Has to be the first one here: the replay lives as long as the process. The user saw the original menu for a moment after every start.
TEST_F(Replay, TheFirstPageAppearsTogetherWithItsArt) {
    const std::vector<uint16_t> px(size_t(MW * MH), kRed);
    SoftCanvas c;
    Player p(c, 1, true);
    LayerId shown = 0;
    // A picture without art comes before it and stays on the screen meanwhile.
    const std::vector<uint16_t> loading(size_t(MW * MH), kBlue);
    const auto publish_page = [&](uint16_t color, const std::vector<uint16_t>& page) {
        const uint64_t before = recorder_stats().frames;
        submit(UiBatch{kFrame, MW, MH, {draw(kFrame, picture(MW, MH, color), 0, 0)}, page});
        wait([&] { return recorder_stats().frames > before; });
    };
    publish_page(kBlue, loading);
    ASSERT_TRUE(wait([&] { return (shown = p.update()) != 0; }));
    ASSERT_EQ(c.layers.at(shown).px[0], rgba_565(kBlue));
    EXPECT_TRUE(wait([&] {
        publish_page(kRed, px);
        shown = p.update();
        if (p.menu().split) return true;
        EXPECT_EQ(c.layers.at(shown).px[0], rgba_565(kBlue)) << "the menu is seen without its art";
        return false;
    }));
    EXPECT_EQ(p.menu().split, 596);
    EXPECT_EQ(p.menu().scene.size(), 1u);
}
// Whoever turned to a page for the first time saw its original for a moment.
TEST_F(Replay, ALaterPageAppearsTogetherWithItsArt) {
    const std::vector<uint16_t> before(size_t(MW * MH), kBlue), page(size_t(MW * MH), kGreen);
    const auto turn_to = [&](uint16_t color, const std::vector<uint16_t>& px, const game::View& view) {
        const uint64_t frames = recorder_stats().frames;
        submit(UiBatch{kFrame, MW, MH, {draw(kFrame, picture(MW, MH, color), 0, 0)}, px, view});
        wait([&] { return recorder_stats().frames > frames; });
    };
    for (const bool ahead : {false, true}) {
        SCOPED_TRACE(ahead);
        SoftCanvas c;
        Player p(c, 1, true);
        attach(1, true, kTextureBudget, ahead);
        turn_to(kBlue, before, {100, 800, true});
        LayerId shown = 0;
        ASSERT_TRUE(wait([&] { return (shown = p.update()) != 0; }));
        constexpr size_t kOfThePack = 4;                    // three images and the picture around the menus
        if (ahead) {
            ASSERT_TRUE(wait([&] { p.update(); return c.textures.size() == 1 + kOfThePack; })) << c.textures.size();
        }
        int turns = 0;
        EXPECT_TRUE(wait([&] {
            ++turns;
            turn_to(kGreen, page, {0, 800, false});
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            shown = p.update();
            if (p.menu().split) return true;
            EXPECT_EQ(c.layers.at(shown).px[0], rgba_565(kBlue)) << "the page is seen without its art";
            EXPECT_TRUE(p.view().wide) << "the page before is shown at the place of this one";
            return false;
        }));
        if (ahead) { EXPECT_EQ(turns, 1); }
        EXPECT_FALSE(p.view().wide);
    }
}
// A minimized window runs no player. All art was loaded again every second and a half meanwhile.
TEST_F(Replay, APlayerThatComesBackKeepsItsTextures) {
    SoftCanvas c;
    Player p(c, 1);
    const auto frame = [&](int i) {
        const int x = i % 20;
        guest_fill({0, 0, W, H}, 0);
        guest_fill({x, 5, x + 3, 8}, kGreen);
        guest_fill({x + 5, 5, x + 8, 8}, kRed);
        return publish({fill(kFrame, {0, 0, W, H}, 0), draw(kFrame, picture(3, 3, kGreen), x, 5), draw(kFrame, picture(3, 3, kRed), x + 5, 5)});
    };
    ASSERT_EQ(frame(0), 0u);
    ASSERT_TRUE(wait([&] { shown(c, p); return c.textures.size() >= 2; }));
    std::this_thread::sleep_for(std::chrono::milliseconds(200));        // the art of the pack
    shown(c, p);
    frame(1);
    expect_guest_picture(shown(c, p), 1);
    for (int round = 0; round < 2; ++round) {
        const int created = c.created;
        const size_t layers = c.layers.size();
        const auto last = shown(c, p);
        for (int i = 0; i < 250; ++i) ASSERT_EQ(frame(i), 0u);
        const int drawn = c.drawn;
        const LayerId l = p.update();                       // what was left waiting
        ASSERT_NE(l, 0u) << "the window is black";
        EXPECT_EQ(c.layers.at(l).px, last);
        EXPECT_EQ(c.drawn, drawn) << "old frames were drawn";
        shown(c, p);
        frame(7);
        expect_guest_picture(shown(c, p), 1);
        EXPECT_EQ(c.created, created) << "a texture was made again";
        EXPECT_EQ(c.layers.size(), layers);
    }
}
// The page was turned while nobody looked, and its art is not there yet.
TEST_F(Replay, APlayerThatComesBackToAnotherPageIsNeverBlack) {
    const std::vector<uint16_t> before(size_t(MW * MH), kBlue), page(size_t(MW * MH), kGreen);
    const auto turn_to = [&](uint16_t color, const std::vector<uint16_t>& px) {
        const uint64_t frames = recorder_stats().frames;
        submit(UiBatch{kFrame, MW, MH, {draw(kFrame, picture(MW, MH, color), 0, 0)}, px});
        wait([&] { return recorder_stats().frames > frames; });
    };
    SoftCanvas c;
    Player p(c, 1, true);
    attach(1, true, kTextureBudget, false);
    turn_to(kBlue, before);
    ASSERT_TRUE(wait([&] { const LayerId l = p.update(); return l && c.layers.at(l).px[0] == rgba_565(kBlue); }));
    for (int i = 0; i < 100; ++i) turn_to(kBlue, before);
    turn_to(kGreen, page);
    EXPECT_TRUE(wait([&] {
        const LayerId l = p.update();
        EXPECT_NE(l, 0u) << "the window is black";
        if (p.menu().split) return true;
        if (l) { EXPECT_EQ(c.layers.at(l).px[0], rgba_565(kBlue)) << "the page is seen without its art"; }
        turn_to(kGreen, page);
        return false;
    }));
    turn_to(kGreen, page);
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    p.update();
    EXPECT_EQ(c.layers.size(), 1u) << "the old layers are given back";
}
// A card that has refused a picture is not filled again with what nobody looks at.
TEST_F(Replay, ACardWithoutRoomGetsOnlyWhatIsSeen) {
    SoftCanvas c;
    c.most_textures = 3;
    Player p(c, 1, true);
    guest_fill({0, 0, W, H}, 0);
    guest_fill({2, 2, 6, 6}, kRed);
    const auto complete = [&] {
        publish({fill(kFrame, {0, 0, W, H}, 0), draw(kFrame, picture(4, 4, kRed), 2, 2)});
        const auto px = shown(c, p);
        return px.size() == size_t(W * H) && px[size_t(2 * W + 2)] == rgba_565(kRed);
    };
    ASSERT_TRUE(wait([&] { shown(c, p); return c.refused > 0; }));
    ASSERT_TRUE(wait(complete));
    const int refused = c.refused;
    for (int i = 0; i < 20; ++i) EXPECT_TRUE(complete());
    EXPECT_EQ(c.refused, refused);
    EXPECT_LE(c.textures.size(), 2u);                                       // the picture, and what is around the page that was last on the whole screen
}
TEST_F(Replay, DrawsCanvasesCopiesAndKeysLikeTheGuest) {
    SoftCanvas c;
    Player p(c, 2);
    guest_fill({0, 0, W, H}, kGreen);
    guest_fill({4, 4, 8, 6}, kRed);   // the canvas is transparent except for this image
    screen[size_t(4 * W + 5)] = kGreen; // its hole
    EXPECT_EQ(publish({fill(kFrame, {0, 0, W, H}, kGreen), base(kCanvas, 10, 6, 0x7c0 | 1), draw(kCanvas, picture(4, 2, kRed, {1}), 1, 1), canvas(kFrame, kCanvas, 3, 3, 10, 6, 0x7c0 | 1)}), 0u);
    expect_guest_picture(shown(c, p), 2);

    // A copy of the screen shown elsewhere keeps the content of the moment it was made.
    Cmd copy;
    copy.op = Cmd::Capture; copy.target = kCopy; copy.source = kFrame; copy.x = 4; copy.y = 4; copy.w = 4; copy.h = 2;
    const auto before = screen;
    guest_fill({0, 0, W, H}, kBlue);
    for (int y = 0; y < 2; ++y) for (int x = 0; x < 4; ++x) screen[size_t((9 + y) * W + 20 + x)] = before[size_t((4 + y) * W + 4 + x)];
    EXPECT_EQ(publish({copy, fill(kFrame, {0, 0, W, H}, kBlue), canvas(kFrame, kCopy, 20, 9, 4, 2, -1)}), 0u);
    expect_guest_picture(shown(c, p), 2);
}
TEST_F(Replay, CorrectsWhatWasNotRecorded) {
    SoftCanvas c;
    Player p(c, 1);
    publish({fill(kFrame, {0, 0, W, H}, 0)});
    guest_fill({9, 9, 12, 10}, kRed); // written behind our back
    EXPECT_GT(publish({}), 0u);
    expect_guest_picture(shown(c, p), 1);
    EXPECT_EQ(publish({}), 0u); // once
}
TEST_F(Replay, ANewPlayerStartsWithTheCurrentPicture) {
    guest_fill({0, 0, W, H}, kRed);
    guest_fill({3, 3, 9, 9}, kGreen);
    publish({fill(kFrame, {0, 0, W, H}, kRed), fill(kFrame, {3, 3, 9, 9}, kGreen)});
    for (int scale : {1, 3}) {
        SoftCanvas c;
        {
            Player p(c, scale);
            expect_guest_picture(shown(c, p), scale);
        }
        EXPECT_TRUE(c.layers.empty());
        EXPECT_TRUE(c.textures.empty());
    }
}
TEST_F(Replay, ShowsReplacementArtInPlaceOfTheOriginal) {
    SoftCanvas c;
    Player p(c, 2);
    guest_fill({0, 0, W, H}, 0);
    guest_fill({10, 5, 13, 8}, kBlue);
    const auto frame = [&] { return publish({fill(kFrame, {0, 0, W, H}, 0), draw(kFrame, picture(3, 3, kBlue), 10, 5)}); };
    EXPECT_EQ(frame(), 0u);
    EXPECT_TRUE(wait([&] { frame(); return shown(c, p)[size_t(10 * W * 2 + 20)] == 0xff00ffffu; }));
    const auto px = shown(c, p);
    EXPECT_EQ(px[size_t(15 * W * 2 + 25)], 0xff00ffffu);
    EXPECT_EQ(px[size_t(15 * W * 2 + 26)], 0xff000000u); // nothing outside the original rectangle
    EXPECT_EQ(frame(), 0u);                               // the reference check still uses the original
}
// Every outline of somebody behind a building is another picture. In a busy town the card had no room for more after 20 minutes.
TEST_F(Replay, OutlinesOfEarlierFramesAreGivenBack) {
    SoftCanvas c;
    Player p(c, 1);
    attach(1, false, kTextureBudget, false);
    guest_fill({0, 0, W, H}, 0);
    size_t most = 0;
    for (int i = 0; i < 300; ++i) {
        ImagePtr outline = picture(3, 2, uint16_t(i * 32 + 2), {4});
        outline->passing = true;
        guest_fill({5, 5, 8, 7}, uint16_t(i * 32 + 2));
        screen[size_t(6 * W + 6)] = 0;
        ASSERT_EQ(publish({fill(kFrame, {0, 0, W, H}, 0), draw(kFrame, outline, 5, 5)}), 0u);
        if (i % 50 == 49) expect_guest_picture(shown(c, p), 1);
        else p.update();
        most = std::max(most, c.textures.size());
    }
    EXPECT_EQ(most, 0u);    // the player has run whole frames
}
// The same with pixels that are read out of the game's memory, as the signs on the small map.
TEST_F(Replay, PixelsOfEarlierFramesAreGivenBack) {
    SoftCanvas c;
    Player p(c, 1);
    attach(1, false, kTextureBudget, false);
    guest_fill({0, 0, W, H}, 0);
    size_t most = 0;
    for (int i = 0; i < 300; ++i) {
        const auto color = uint16_t(i * 32 + 2);
        Cmd k;
        k.op = Cmd::Patch; k.target = kFrame; k.x = 5; k.y = 5; k.clip = {5, 5, 8, 7}; k.key = 1;
        k.pixels = std::make_shared<Pixels>(Pixels{3, 2, {color, color, color, color, 1, color}});
        guest_fill({5, 5, 8, 7}, color);
        screen[size_t(6 * W + 6)] = 0;
        ASSERT_EQ(publish({fill(kFrame, {0, 0, W, H}, 0), std::move(k)}), 0u);
        if (i % 50 == 49) expect_guest_picture(shown(c, p), 1);
        else p.update();
        most = std::max(most, c.textures.size());
    }
    EXPECT_LE(most, 3u);    // given back with the next frame
}
TEST_F(Replay, ACardWithoutRoomForMorePicturesRecovers) {
    SoftCanvas c;
    c.most_textures = 4;
    Player p(c, 1);
    attach(1, false, kTextureBudget, false);
    const auto frame = [&](int first) {
        std::vector<Cmd> all{fill(kFrame, {0, 0, W, H}, 0)};
        guest_fill({0, 0, W, H}, 0);
        for (int i = 0; i < 4; ++i) {
            const auto color = uint16_t((first + i) * 64 + 2);
            all.push_back(draw(kFrame, picture(4, 4, color, {5}), i * 6, 2));
            guest_fill({i * 6, 2, i * 6 + 4, 6}, color);
            screen[size_t(3 * W + i * 6 + 1)] = 0;
        }
        publish(std::move(all));
    };
    frame(1);
    expect_guest_picture(shown(c, p), 1);
    frame(11);
    shown(c, p);                                            // refused: the old four are still there
    const auto complete = [&](int first) {
        frame(first);
        const auto px = shown(c, p);
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) if (px[size_t(y * W + x)] != rgba_565(screen[size_t(y * W + x)])) return false;
        return true;
    };
    EXPECT_TRUE(wait([&] { return complete(11); }));
    EXPECT_EQ(c.textures.size(), 4u);
    frame(11);
    expect_guest_picture(shown(c, p), 1);
    // Refused again before the next restart is allowed: it has to come later, although nothing is refused then.
    c.most_textures = 0;
    frame(21);
    shown(c, p);
    c.most_textures = 1000;
    EXPECT_FALSE(complete(21));
    EXPECT_TRUE(wait([&] { return complete(21); }));
    frame(21);
    expect_guest_picture(shown(c, p), 1);
}
TEST_F(Replay, IsoViewHidesPeopleBehindLaterObjectsAndAppliesLight) {
    SoftCanvas c;
    Player p(c, 1);
    IsoBatch b;
    b.canvas = kIso; b.w = W; b.h = H;
    Cmd person = draw(0, picture(6, 2, kRed), 2, 2), wall = draw(0, picture(3, 2, kGreen), 4, 2), again = person;
    person.op = Cmd::Marker; again.op = Cmd::Reveal;
    b.cmds = {person, wall, again};
    b.color.assign(W * H, 0);
    for (int y = 2; y < 4; ++y) for (int x = 2; x < 8; ++x) b.color[size_t(y * W + x)] = x >= 4 && x < 7 ? kGreen : kRed;
    b.light.assign(W * H, 4);           // dark; with less, the pattern in the light goes below 0, which counts as bright
    std::fill_n(b.light.begin() + 2 * W, W, uint8_t(0xff)); // only row 2 is lit
    const Stats before = recorder_stats();
    submit(std::move(b));
    Cmd show = canvas(kFrame, kIso, 0, 0, W, H, -1);
    show.pixels = std::make_shared<Pixels>(W, H, screen);
    EXPECT_EQ(publish({show}), 0u);
    EXPECT_EQ(recorder_stats().fallbacks, before.fallbacks);
    const auto px = shown(c, p);
    ASSERT_EQ(px.size(), size_t(W * H));
    EXPECT_GT(px[2 * W + 2] & 255, 230u);           // red person
    EXPECT_GT(px[2 * W + 5] >> 8 & 255, 230u);      // wall in front
    EXPECT_LT(px[2 * W + 5] & 255, 10u);
    EXPECT_EQ(px[3 * W + 2], 0xff000000u);          // dark row
}
TEST_F(Replay, SplitsAMenuOnlyWhileNothingElseIsLeftOfTheColumn) {
    std::vector<uint16_t> px(size_t(MW * MH), kRed);
    const auto paint = [&](Box b, uint16_t c) { draw_fill({px.data(), MW, MH, MW}, b, c); };
    const auto publish = [&](std::vector<Cmd> cmds) {
        const uint64_t before = recorder_stats().frames;
        submit(UiBatch{kFrame, MW, MH, std::move(cmds), px});
        wait([&] { return recorder_stats().frames > before; });
    };
    const auto split = [&](Player& p) { std::this_thread::sleep_for(std::chrono::milliseconds(30)); p.update(); return p.menu().split; };
    const auto menu = [] { return draw(kFrame, picture(MW, MH, kRed), 0, 0); };
    {
        SoftCanvas c;
        Player narrow(c, 1);
        publish({menu()});
        EXPECT_EQ(split(narrow), 0);
    }
    SoftCanvas c;
    Player p(c, 1, true);
    ASSERT_TRUE(wait([&] { publish({menu()}); return split(p) == 596; })); // once its art is loaded
    EXPECT_EQ(p.menu().scene.size(), 1u);
    EXPECT_EQ(p.menu().overlay.size(), 1u);
    paint({600, 200, 790, 500}, kGreen); // a page in the column
    publish({fill(kFrame, {600, 200, 790, 500}, kGreen)});
    EXPECT_EQ(split(p), 596);
    paint({300, 200, 700, 300}, kBlue); // a message box across the split
    publish({fill(kFrame, {300, 200, 700, 300}, kBlue)});
    EXPECT_EQ(split(p), 0);
    paint({0, 0, MW, MH}, kRed);
    publish({menu()});
    EXPECT_EQ(split(p), 596);
}
TEST_F(Replay, ALiveMenuStaysSplitUnlessABoxCrossesTheColumn) {
    std::vector<uint16_t> px(size_t(MW * MH), kGreen);
    const auto publish = [&](std::vector<Cmd> cmds) {
        const uint64_t before = recorder_stats().frames;
        submit(UiBatch{kFrame, MW, MH, std::move(cmds), px});
        wait([&] { return recorder_stats().frames > before; });
    };
    const auto paint = [&](Box b, uint16_t c) { draw_fill({px.data(), MW, MH, MW}, b, c); publish({fill(kFrame, b, c)}); };
    const auto page = [&](Box clip) {
        draw_fill({px.data(), MW, MH, MW}, clip, kGreen);
        Cmd c = draw(kFrame, picture(MW, MH, kGreen), 0, 0);
        c.clip = clip;
        publish({c});
    };
    SoftCanvas c;
    Player p(c, 1, true);
    const auto split = [&] { std::this_thread::sleep_for(std::chrono::milliseconds(30)); p.update(); return p.menu().split; };
    ASSERT_TRUE(wait([&] { page({0, 0, MW, MH}); return split() == 596; }));
    EXPECT_TRUE(p.menu().live);
    paint({85, 200, 511, 300}, kBlue);  // a box in the left part
    EXPECT_EQ(split(), 596);
    paint({500, 200, 700, 220}, kBlue); // a tooltip
    EXPECT_EQ(split(), 596);
    paint({187, 200, 700, 300}, kBlue);
    EXPECT_EQ(split(), 0);
    page({0, 0, MW, 250});              // only a part of the box is gone
    EXPECT_EQ(split(), 0);
    page({180, 190, 710, 310});
    EXPECT_EQ(split(), 596);
}
TEST_F(Replay, AMenuStaysSplitWhenItsFramesArriveOneFrameLater) {
    std::vector<uint16_t> px(size_t(MW * MH), kGreen);
    const auto publish = [&](Cmd c) {
        const uint64_t before = recorder_stats().frames;
        submit(UiBatch{kFrame, MW, MH, {std::move(c)}, px});
        wait([&] { return recorder_stats().frames > before; });
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
    };
    SoftCanvas c;
    Player p(c, 1, true);
    ASSERT_TRUE(wait([&] { publish(draw(kFrame, picture(MW, MH, kGreen), 0, 0)); p.update(); return p.menu().split == 596; }));
    std::fill(px.begin() + 3, px.end(), kBlue);
    publish(draw(kFrame, frames_picture(), 0, 0));
    p.update();
    EXPECT_EQ(p.menu().split, 596);
}
TEST_F(Replay, AClearedWideFrameDoesNotKeepALiveMenuInOnePiece) {
    constexpr int wide = 1066;
    std::vector<uint16_t> px(size_t(wide * MH), 0);
    draw_fill({px.data(), wide, MH, wide}, {0, 0, MW, MH}, kGreen);
    SoftCanvas c;
    Player p(c, 1, true);
    EXPECT_TRUE(wait([&] {
        const uint64_t before = recorder_stats().frames;
        submit(UiBatch{kFrame, wide, MH, {fill(kFrame, {0, 0, wide, MH}, 0), draw(kFrame, picture(MW, MH, kGreen), 0, 0)}, px});
        wait([&] { return recorder_stats().frames > before; });
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        p.update();
        return p.menu().split == 596;
    }));
}
TEST_F(Replay, ShowsArtForAPictureNamedAtRunTime) {
    SoftCanvas c;
    Player p(c, 2);
    auto named = picture(5, 4, kGreen);
    decode(*named);
    replace_image(named->hash, "hd.png");
    guest_fill({0, 0, W, H}, 0);
    guest_fill({10, 5, 15, 9}, kGreen);
    const auto frame = [&] { return publish({fill(kFrame, {0, 0, W, H}, 0), draw(kFrame, picture(5, 4, kGreen), 10, 5)}); };
    EXPECT_TRUE(wait([&] {
        EXPECT_EQ(frame(), 0u);
        const auto px = shown(c, p);                        // nothing until the art is there
        return !px.empty() && px[size_t(10 * W * 2 + 20)] == 0xff00ffffu;
    }));
}

// A town or a restaurant opens. Its art comes from pipes, so it is there when the test wants it.
struct OpeningView : Replay {
    static constexpr uint32_t kArt = 0xff00ffffu;
    SoftCanvas c;
    std::optional<Player> p;
    std::vector<std::filesystem::path> unread;

    void SetUp() override {
        p.emplace(c, 1);
        attach(1, false, kTextureBudget, false);
        guest_fill({0, 0, W, H}, kGreen);
        publish({fill(kFrame, {0, 0, W, H}, kGreen)});
        ASSERT_TRUE(wait([&] { return color_at(0, 0) == rgba_565(kGreen); }));
    }
    // Whoever still waits for art gets it, so that the replay ends. Nobody may have asked for it when a test has failed.
    void TearDown() override {
        for (const auto& file : unread) {
            const auto pipe = file.string() + ".pipe";
            std::filesystem::rename(file, pipe);
            std::filesystem::copy_file(dir / "hd.png", file);
            if (const int to = open(pipe.c_str(), O_WRONLY | O_NONBLOCK); to >= 0) close(to);
            std::filesystem::remove(pipe);
        }
    }
    // Art that takes its time. Named while no player asks for it, so that only the picture does.
    std::filesystem::path slow_art(const ImagePtr& m) {
        const auto file = dir / std::format("slow-{:04x}.png", m->px.empty() ? (decode(*m), m->px[0]) : m->px[0]);
        EXPECT_EQ(mkfifo(file.c_str(), 0600), 0);
        name_art(m, file);
        unread.push_back(file);
        return file;
    }
    void name_art(const ImagePtr& m, const std::filesystem::path& file) {
        detach();
        decode(*m);
        replace_image(m->hash, file.filename().string());
        publish({});
        attach(1, false, kTextureBudget, false);
        publish({});
        ASSERT_TRUE(wait([&] { return color_at(0, 0) == rgba_565(screen[0]); }));
    }
    void deliver(std::filesystem::path file) {  // waits until somebody reads
        std::ifstream art(dir / "hd.png", std::ios::binary);
        { std::ofstream out(file, std::ios::binary); out << art.rdbuf(); }
        std::erase(unread, file);
        std::filesystem::remove(file);
        std::filesystem::copy_file(dir / "hd.png", file);
    }
    static uint32_t lit(uint32_t color) {       // full daylight of the game is 31/32
        uint32_t out = 0xff000000u;
        for (int s = 0; s < 24; s += 8) out |= (color >> s & 255) * 247 / 255 << s;
        return out;
    }
    uint32_t color_at(int x, int y) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        const LayerId l = p->update();
        return l ? c.layers.at(l).px.at(size_t(y * W + x)) : 0;
    }
    // One picture of the view with things in it at x = 0, 4, 8..., and what the game shows of it.
    void draw_view(bool opens, const std::vector<uint16_t>& things, uint32_t redrawn = ~0u, std::vector<Cmd> windows = {}) {
        IsoBatch b;
        b.canvas = kIso; b.opens = opens; b.w = W; b.h = H;
        b.color.assign(W * H, 0);
        b.light.assign(W * H, 0xff);
        for (size_t i = 0; i < things.size(); ++i) {
            b.cmds.push_back(draw(0, picture(3, 3, things[i]), int(i) * 4, 0));
            draw_fill({b.color.data(), W, H, W}, {int(i) * 4, 0, int(i) * 4 + 3, 3}, things[i]);
        }
        screen = b.color;
        submit(std::move(b));
        Cmd show = canvas(kFrame, kIso, 0, 0, W, H, -1);
        show.pixels = std::make_shared<Pixels>(W, H, screen);
        std::vector<Cmd> cmds{std::move(show)};
        for (Cmd& w : windows) { draw_fill({screen.data(), W, H, W}, w.clip, w.image->px[0]); cmds.push_back(std::move(w)); }
        const Stats before = recorder_stats();
        submit(UiBatch{kFrame, W, H, std::move(cmds), screen, {}, redrawn});
        ASSERT_TRUE(wait([&] { return recorder_stats().frames > before.frames; }));
        EXPECT_EQ(recorder_stats().fallbacks, before.fallbacks);
    }
};
// In the first seconds of a town some houses had their old look.
TEST_F(OpeningView, AppearsTogetherWithItsArt) {
    constexpr uint16_t kHouse = 0x1234, kNext = 0x2345;
    const auto house = slow_art(picture(3, 3, kHouse)), next = slow_art(picture(3, 3, kNext));
    draw_view(true, {kHouse});
    for (int i = 0; i < 200; ++i) {
        ASSERT_EQ(color_at(20, 10), rgba_565(kGreen)) << "the town is seen without its art, picture " << i;
        draw_view(false, {kHouse});
    }
    deliver(house);
    const int drawn = c.drawn;
    ASSERT_TRUE(wait([&] {
        draw_view(false, {kHouse});
        const uint32_t now = color_at(1, 1);
        EXPECT_TRUE(now == rgba_565(kGreen) || now == lit(kArt)) << std::hex << now;
        return now == lit(kArt);
    }));
    EXPECT_EQ(color_at(20, 10), 0xff000000u);
    EXPECT_LT(c.drawn - drawn, 50) << "the player drew every picture that nobody was to see";
    // Now the user scrolls, and another house comes into the view. That does not wait.
    draw_view(false, {kHouse, kNext});
    EXPECT_EQ(color_at(5, 1), lit(rgba_565(kNext)));
    EXPECT_EQ(color_at(1, 1), lit(kArt));
    deliver(next);
    EXPECT_TRUE(wait([&] { draw_view(false, {kHouse, kNext}); return color_at(5, 1) == lit(kArt); }));
}
// The windows around the view are drawn once and not again when it changes.
TEST_F(OpeningView, WaitsForTheArtOfItsWindows) {
    constexpr uint16_t kButton = 0x3456;
    const auto button = slow_art(picture(3, 3, kButton));
    const auto windows = [&] { auto m = picture(3, 3, kButton); decode(*m); return std::vector<Cmd>{draw(kFrame, std::move(m), 20, 8)}; };
    const auto view = [&](uint32_t redrawn, bool with_windows, bool opens = false) {
        const auto before = screen;
        if (with_windows) return draw_view(opens, {}, redrawn, windows());
        // The game leaves the windows alone, so what it drew of the view is not below them.
        IsoBatch b;
        b.canvas = kIso; b.w = W; b.h = H;
        b.color.assign(W * H, 0);
        b.light.assign(W * H, 0xff);
        submit(std::move(b));
        Cmd show = canvas(kFrame, kIso, 0, 0, W, 8, -1);
        show.pixels = std::make_shared<Pixels>(W, 8, std::vector<uint16_t>(W * 8, 0));
        const Stats stats = recorder_stats();
        submit(UiBatch{kFrame, W, H, {std::move(show)}, before, {}, redrawn});
        ASSERT_TRUE(wait([&] { return recorder_stats().frames > stats.frames; }));
        EXPECT_EQ(recorder_stats().fallbacks, stats.fallbacks);
    };
    const uint32_t redrawn = full_redraws();
    view(redrawn, true, true);
    deliver(button);
    ASSERT_TRUE(wait([&] { return full_redraws() != redrawn; }));
    for (int i = 0; i < 20; ++i) {
        view(redrawn, false);
        ASSERT_EQ(color_at(0, 15), rgba_565(kGreen)) << "a button has its old look";
    }
    view(full_redraws(), true);
    EXPECT_EQ(color_at(21, 9), kArt);
    EXPECT_EQ(color_at(0, 15), 0xff000000u);
}
TEST_F(OpeningView, DoesNotWaitForArtThatIsMissingOrBroken) {
    constexpr uint16_t kNoArt = 0x4567, kBroken = 0x5678, kGone = 0x6789;
    std::ofstream(dir / "broken.png") << "this is no picture";
    name_art(picture(3, 3, kBroken), dir / "broken.png");
    name_art(picture(3, 3, kGone), dir / "there-is-no-such-file.png");
    const auto begin = std::chrono::steady_clock::now();
    draw_view(true, {kNoArt});
    EXPECT_EQ(color_at(1, 1), lit(rgba_565(kNoArt)));
    draw_view(true, {kBroken, kGone});
    ASSERT_TRUE(wait([&] { draw_view(false, {kBroken, kGone}); return color_at(1, 1) == lit(rgba_565(kBroken)); }));
    EXPECT_EQ(color_at(5, 1), lit(rgba_565(kGone)));
    EXPECT_LT(std::chrono::steady_clock::now() - begin, std::chrono::milliseconds(2500));
}
TEST_F(OpeningView, DoesNotWaitForEver) {
    constexpr uint16_t kHouse = 0x789a;
    slow_art(picture(3, 3, kHouse));
    const auto begin = std::chrono::steady_clock::now();
    draw_view(true, {kHouse});
    ASSERT_TRUE(wait([&] { draw_view(false, {kHouse}); return color_at(1, 1) != rgba_565(kGreen); }));
    EXPECT_EQ(color_at(1, 1), lit(rgba_565(kHouse)));
    EXPECT_EQ(color_at(20, 10), 0xff000000u);
    EXPECT_GT(std::chrono::steady_clock::now() - begin, std::chrono::milliseconds(2500));
}
// Whoever leaves a town before it was complete waits for the page only.
TEST_F(OpeningView, IsForgottenWhenAPageComes) {
    constexpr uint16_t kHouse = 0x89ab;
    slow_art(picture(3, 3, kHouse));
    draw_view(true, {kHouse});
    ASSERT_EQ(color_at(20, 10), rgba_565(kGreen));
    const std::vector<uint16_t> page(size_t(MW * MH), kBlue);
    const auto begin = std::chrono::steady_clock::now();
    submit(UiBatch{kFrame, MW, MH, {draw(kFrame, picture(MW, MH, kBlue), 0, 0)}, page});
    EXPECT_TRUE(wait([&] { return color_at(0, 0) == rgba_565(kBlue); }));
    EXPECT_LT(std::chrono::steady_clock::now() - begin, std::chrono::milliseconds(2000));
}
