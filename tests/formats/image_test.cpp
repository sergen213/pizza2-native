#include "builder.h"
#include "formats/animation.h"
#include "formats/font.h"
#include "formats/picture.h"

namespace pc2::formats {
namespace {
constexpr uint32_t gray(uint32_t v, uint32_t alpha = 255) { return v | v << 8 | v << 16 | alpha << 24; }

struct Decoded { Image image; uint64_t hash = 0; size_t left_over = 0; };
std::optional<Decoded> load(Bytes file) {
    std::string error;
    const auto s = parse_sprite(file, error);
    if (!s) return {};
    size_t used = 0;
    auto image = decode(s->pixels, s->colors, &used);
    const uint64_t hash = content_hash(s->pixels, s->colors);
    EXPECT_EQ(image.has_value(), hash != 0);
    if (!image) return {};
    return Decoded{std::move(*image), hash, s->pixels.data.size() - used};
}

// 4x2 picture: row 0 = .AB. and row 1 = C..D, dots transparent.
const std::vector<uint32_t> kExpected = {0, gray(80), gray(160), 0, gray(240), 0, 0, gray(8)};

TEST(Sprite, AllEncodingsOfOnePictureAgree) {
    const std::vector<uint8_t> keyed = {7, 80, 160, 7, 240, 7, 7, 8};
    const std::vector<uint8_t> rle = {7, 1, 80, 160, 7, 1, 240, 7, 2, 8};
    const std::vector<uint8_t> alpha = {0, 1, 60, 80, 60, 160, 0, 1, 60, 240, 0, 2, 60, 8};
    const auto a = load(make_sprite(kKeyed, 8, 4, 2, keyed, 7)), b = load(make_sprite(kKeyed | kRle, 8, 4, 2, rle, 7)), c = load(make_sprite(kKeyed | kRle | kAlpha, 8, 4, 2, alpha));
    ASSERT_TRUE(a && b && c);
    EXPECT_EQ(a->image.rgba, kExpected);
    EXPECT_EQ(b->image.rgba, kExpected);
    EXPECT_EQ(c->image.rgba, kExpected);
    EXPECT_EQ(a->hash, b->hash);
    EXPECT_EQ(a->hash, c->hash);
    EXPECT_EQ(b->left_over, 0u);

    // The same picture with RGB555 pixels.
    const auto wide = [](int v) { return v >> 3 << 10 | v >> 3 << 5 | v >> 3; };
    const auto d = load(make_sprite(kKeyed | kRle, 16, 4, 2, Builder().u16(0x3e0).u16(1).u16(wide(80)).u16(wide(160)).u16(0x3e0).u16(1).u16(wide(240)).u16(0x3e0).u16(2).u16(wide(8)).bytes, 0x3e0));
    const auto e = load(make_sprite(kKeyed | kAlpha, 16, 4, 2, Builder().u16(0).u16(1).u16(0x3c00).u16(wide(80)).u16(0x3c00).u16(wide(160)).u16(0).u16(1).u16(0x3c00).u16(wide(240)).u16(0).u16(2).u16(0x3c00).u16(wide(8)).bytes));
    ASSERT_TRUE(d && e);
    EXPECT_EQ(d->hash, a->hash);
    EXPECT_EQ(e->hash, a->hash);
    EXPECT_EQ(d->image.rgba, e->image.rgba);
}

TEST(Sprite, HashSeesPositionCoverageAndSize) {
    const auto hash = [](int flags, int w, int h, std::vector<uint8_t> p) { const auto d = load(make_sprite(flags, 8, w, h, p, 7)); return d ? d->hash : 0; };
    const uint64_t base = hash(kKeyed, 4, 1, {7, 80, 160, 7});
    EXPECT_NE(base, hash(kKeyed, 4, 1, {80, 7, 160, 7}));
    EXPECT_NE(base, hash(kKeyed, 4, 1, {7, 160, 80, 7}));
    EXPECT_NE(base, hash(kKeyed, 2, 2, {7, 80, 160, 7}));
    EXPECT_NE(base, hash(kKeyed | kAlpha, 4, 1, {0, 1, 56, 80, 60, 160, 0, 1}));
    EXPECT_EQ(base, hash(kKeyed | kAlpha, 4, 1, {0, 1, 60, 80, 60, 160, 0, 1}));
}

// The engine converts palettes to 16 bit and, on 565 displays, rewrites opaque 16-bit pixels in place.
TEST(Sprite, HashSurvivesLoadingIntoTheGuest) {
    std::vector<uint8_t> bgr(768);
    for (size_t i = 0; i < 768; ++i) bgr[i] = uint8_t(i * 37);
    uint16_t t555[256], t565[256];
    for (size_t i = 0; i < 256; ++i) {
        const int b = bgr[3 * i] >> 3, g = bgr[3 * i + 1] >> 3, r = bgr[3 * i + 2] >> 3;
        t555[i] = uint16_t(r << 10 | g << 5 | b);
        t565[i] = uint16_t(r << 11 | g << 6 | b);
    }
    const std::vector<uint8_t> indexed = {1, 200, 33, 90};
    const PixelView v{0, 8, 2, 2, 0, indexed};
    const uint64_t file = content_hash(v, {.bgr = bgr});
    EXPECT_NE(file, 0u);
    EXPECT_EQ(file, content_hash(v, {.table = t555}));
    EXPECT_EQ(file, content_hash(v, {.table = t565, .table_is_565 = true}));
    EXPECT_EQ(content_hash(v, {}), 0u);

    Builder p555, p565;
    for (const uint8_t i : indexed) { p555.u16(t555[i]); p565.u16(t565[i]); }
    EXPECT_EQ(file, content_hash({0, 16, 2, 2, 0, p555.bytes}, {}));
    EXPECT_EQ(file, content_hash({0, 16, 2, 2, 0, p565.bytes}, {.pixels_are_565 = true}));
}

TEST(Sprite, RunsAreCutAtTheRowEnd) {
    const auto d = load(make_sprite(kKeyed | kRle, 8, 2, 2, std::vector<uint8_t>{7, 200, 80, 160}, 7));
    ASSERT_TRUE(d);
    EXPECT_EQ(d->image.rgba, (std::vector<uint32_t>{0, 0, gray(80), gray(160)}));
}

TEST(Sprite, RejectsDamageAndHugeSizes) {
    expect_robust(make_sprite(kKeyed | kRle, 8, 4, 2, std::vector<uint8_t>{7, 1, 80, 160, 7, 1, 240, 7, 2, 8}, 7), [](Bytes b) { return load(b).has_value(); });
    expect_robust(make_sprite(kAlpha, 16, 2, 1, Builder().u16(0x2000).u16(5).u16(0).u16(1).bytes), [](Bytes b) { return load(b).has_value(); });
    const std::vector<uint8_t> little(16, 7);
    for (const int flags : {0, int(kKeyed), kKeyed | kRle, int(kAlpha)}) {
        EXPECT_FALSE(load(make_sprite(flags, 8, 32767, 32767, little, 7))) << flags;
        EXPECT_FALSE(load(make_sprite(flags, 8, 32767, 1000, little, 7))) << flags;
        EXPECT_FALSE(load(make_sprite(flags, 8, -1, 4, little, 7))) << flags;
    }
    EXPECT_FALSE(load(make_sprite(0, 24, 1, 1, little)));
    EXPECT_FALSE(load(make_sprite(kAlpha, 8, 1, 1, std::vector<uint8_t>{64, 1}))); // coverage above 15
    const auto empty = load(make_sprite(kKeyed | kRle, 8, 0, 0, {}));
    ASSERT_TRUE(empty);
    EXPECT_TRUE(empty->image.rgba.empty());
}

// Two frames (one skipped by the engine), one walking sequence.
std::vector<uint8_t> make_animation(int version) {
    Builder b;
    b.u32(1).u32(2).u32(2).u32(version ? 0xca420000u | uint32_t(version) : 0).u32(0);
    sprite_info(b, kKeyed | kRle | kOffset, 8, 0, 0, 0, 7);
    Builder s;
    if (version) {
        s.u16(0).u16(1).u8(3).u8(1);
        for (int i = 1; i < 16; ++i) s.u16(-1).u16(0).u16(0);
        s.put<double>(-0.5).put<double>(0.25).zeros(16).text("walk", 16).u8(12);
    } else {
        s.text("walk", 16).u32(0).u32(1).u32(1).u32(3);
        for (int i = 1; i < 6; ++i) s.u32(0xffffffff).u32(0).u32(0).u32(0);
        s.put<double>(-0.5).put<double>(0.25).put<double>(0.012);
    }
    b.raw(s.zeros(0x98 - s.bytes.size()).bytes);
    Builder f;
    for (const int v : {2, 5, 2, 6, 10, 0, 20, 0}) f.u16(v); // widths, heights, x, y
    for (const int size : {4, 0}) version == 2 ? f.u32(uint32_t(size)) : f.u16(size);
    if (version == 0) f.zeros(2);
    f.raw(std::vector<uint8_t>{80, 160, 7, 2}).raw(gray_palette());
    return b.u32(uint32_t(f.bytes.size()) + 4).raw(f.bytes).bytes;
}

TEST(Animation, ReadsEveryVersion) {
    uint64_t hash = 0;
    for (const int version : {0, 1, 2}) {
        SCOPED_TRACE(version);
        std::string error;
        const auto file = make_animation(version);
        const auto a = parse_animation(file, error);
        ASSERT_TRUE(a) << error;
        EXPECT_EQ(a->version, version);
        ASSERT_EQ(a->frames.size(), 2u);
        EXPECT_EQ(a->frames[0].x, 10);
        EXPECT_EQ(a->frames[0].y, 20);
        EXPECT_EQ(a->frames[1].width, 0);
        const auto image = decode(a->pixels(a->frames[0]), a->colors);
        ASSERT_TRUE(image);
        EXPECT_EQ(image->rgba, (std::vector<uint32_t>{gray(80), gray(160), 0, 0}));
        const uint64_t h = content_hash(a->pixels(a->frames[0]), a->colors);
        EXPECT_TRUE(hash == 0 || hash == h);
        hash = h;
        ASSERT_EQ(a->sequences.size(), 1u);
        const auto& s = a->sequences[0];
        EXPECT_EQ(s.name, "walk");
        EXPECT_EQ(s.fps, 12);
        EXPECT_EQ(s.step_x, -0.5);
        EXPECT_EQ(s.step_y, 0.25);
        ASSERT_EQ(s.segments.size(), 1u);
        EXPECT_EQ(s.segments[0].last, 1);
        EXPECT_EQ(s.segments[0].repeats, 3);
        EXPECT_TRUE(s.segments[0].ping_pong);
    }
}

TEST(Animation, RejectsDamage) {
    for (const int version : {0, 1, 2})
        expect_robust(make_animation(version), [](Bytes b) {
            std::string error;
            const auto a = parse_animation(b, error);
            if (a) for (const auto& f : a->frames) content_hash(a->pixels(f), a->colors);
            return a.has_value();
        });
}

Builder tga_header(int type, int bpp, int width, int height, bool top_down) {
    Builder b;
    b.u8(2).u8(bpp == 8).u8(type).u16(0).u16(bpp == 8 ? 256 : 0).u8(bpp == 8 ? 24 : 0).u32(0).u16(width).u16(height).u8(bpp).u8(top_down ? 0x20 : 0).text("id", 2);
    if (bpp == 8) b.raw(gray_palette());
    return b;
}

TEST(Picture, TgaOrientationAndRle) {
    const std::vector<uint32_t> expected = {gray(1), gray(2), gray(3), gray(3)};
    const auto decode_file = [](Bytes file) {
        std::string error;
        const auto p = decode_tga(file, error);
        return p ? decode(p->pixels(), p->colors())->rgba : std::vector<uint32_t>();
    };
    EXPECT_EQ(decode_file(tga_header(1, 8, 2, 2, false).u8(3).u8(3).u8(1).u8(2).bytes), expected);
    EXPECT_EQ(decode_file(tga_header(1, 8, 2, 2, true).u8(1).u8(2).u8(3).u8(3).bytes), expected);
    EXPECT_EQ(decode_file(tga_header(9, 8, 2, 2, true).u8(1).u8(1).u8(2).u8(0x81).u8(3).bytes), expected);
    EXPECT_EQ(decode_file(tga_header(10, 16, 2, 1, false).u8(0x81).u16(0x7c00).bytes), (std::vector<uint32_t>{0xff0000ff, 0xff0000ff}));
    EXPECT_EQ(decode_file(tga_header(2, 24, 1, 1, false).u8(10).u8(20).u8(30).bytes), (std::vector<uint32_t>{0xff0a141e}));
}

TEST(Picture, RejectsDamage) {
    const auto tga = [](Bytes b) { std::string error; const auto p = decode_tga(b, error); return p && decode(p->pixels(), p->colors()); };
    expect_robust(tga_header(1, 8, 2, 2, false).u32(0).bytes, tga);
    expect_robust(tga_header(9, 8, 4, 2, false).u8(0x83).u8(1).u8(3).u32(0).bytes, tga);
    EXPECT_FALSE(tga(tga_header(10, 16, 65535, 65535, false).u8(0xff).u16(1).bytes));
    EXPECT_FALSE(tga(tga_header(10, 16, 5000, 5000, false).u8(0xff).u16(1).bytes));

    Builder pcx;
    pcx.u8(10).u8(5).u8(1).u8(8).u16(0).u16(0).u16(2).u16(0).zeros(53).u8(1).u16(4).zeros(60).u8(0xc2).u8(9).u8(5).u8(0).u8(12);
    for (int i = 0; i < 256; ++i) pcx.u8(i).u8(0).u8(0);
    std::string error;
    const auto p = decode_pcx(pcx.bytes, error);
    ASSERT_TRUE(p) << error;
    EXPECT_EQ(decode(p->pixels(), p->colors())->rgba, (std::vector<uint32_t>{0xff000009, 0xff000009, 0xff000005}));
    expect_robust(pcx.bytes, [](Bytes b) { std::string e; return decode_pcx(b, e).has_value(); });
}

TEST(Font, ReadsGlyphs) {
    constexpr int glyph = 'A' - Font::kFirst;
    Builder b;
    const auto column = [&](int value) { for (int i = 0; i < Font::kCount; ++i) b.u8(i == glyph ? value : 0); };
    column(6); column(2); column(1); column(4);
    for (int i = 0; i < Font::kCount; ++i) b.u16(i == glyph ? 6 : 0);
    column(5);
    b.u16(14).u16(11).raw(std::vector<uint8_t>{15, 0, 2, 0, 1, 5}).u8(0).u8(1);
    b.bytes[size_t(4 * Font::kCount + 2 * glyph)] = 8;
    std::string error;
    const auto f = parse_font(b.bytes, error);
    ASSERT_TRUE(f) << error;
    EXPECT_EQ(f->line_height, 14);
    EXPECT_EQ(f->baseline, 11);
    const Glyph& g = f->glyphs[glyph];
    EXPECT_EQ(g.width, 3);
    EXPECT_EQ(g.advance, 5);
    const auto image = decode_glyph(g);
    ASSERT_TRUE(image);
    EXPECT_EQ(image->rgba, (std::vector<uint32_t>{0xffffffff, 0, 0, 0, 0x55ffffff, 0}));
    expect_robust(b.bytes, [](Bytes d) {
        std::string e;
        const auto font = parse_font(d, e);
        if (font) for (const Glyph& x : font->glyphs) decode_glyph(x);
        return font.has_value();
    });
}
} // namespace
} // namespace pc2::formats
