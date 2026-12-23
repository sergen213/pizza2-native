#include "builder.h"
#include "formats/data.h"

namespace pc2::formats {
namespace {
template <class F> auto quiet(F parse) { return [parse](Bytes b) { std::string error; const auto r = parse(b, error); EXPECT_NE(r.has_value(), !error.empty()); return r.has_value(); }; }

TEST(Data, LanguageStrings) {
    const auto file = Builder().u32(3).text("one", 4).u8(0).text("three", 6).bytes;
    std::string error;
    const auto s = parse_language(file, error);
    ASSERT_TRUE(s) << error;
    EXPECT_EQ(*s, (std::vector<std::string_view>{"one", "", "three"}));
    expect_robust(file, quiet(parse_language));
}

TEST(Data, PaletteDatabase) {
    const auto file = Builder().u32(2).zeros(768).raw(gray_palette()).bytes;
    std::string error;
    const auto p = parse_palette_db(file, error);
    ASSERT_TRUE(p && p->size() == 2);
    EXPECT_EQ((*p)[1][767], 255);
    expect_robust(file, quiet(parse_palette_db));
}

TEST(Data, IsoIndex) {
    const auto file = Builder().u32(2).u8(1).text("HOUSE.SPR", 50).u32(1).u32(1).u32(0).u32(1).u32(0x04030201).zeros(15).text("SMOKE.ANI", 50)
        .u8(0).text("EXIT.SPR", 50).u32(0).u32(0).u32(0).u32(0).bytes;
    std::string error;
    const auto s = parse_iso_index(file, error);
    ASSERT_TRUE(s && s->size() == 2) << error;
    EXPECT_TRUE((*s)[0].light && (*s)[0].shadow && !(*s)[0].glow);
    ASSERT_EQ((*s)[0].animations.size(), 1u);
    EXPECT_EQ((*s)[0].animations[0].name, "SMOKE.ANI");
    EXPECT_EQ((*s)[1].name, "EXIT.SPR");
    EXPECT_EQ((*s)[1].kind, 0);
    expect_robust(file, quiet(parse_iso_index));
}

TEST(Data, IsoMap) {
    Builder b;
    b.u32(0x10).u32(0).u32(64).u32(32).u32(0).u32(0).u32(3).u32(2).zeros(24).zeros(24).text("berlin.tga", 30).zeros(6).u32(1).u32(0);
    b.u8(0).u16(5).u8(2).u8(0).u32(4).u32(100).u32(200);
    for (int i = 0; i < 8; ++i) b.u16(i == 0 ? 3 : 0xffff);
    b.u8(0);
    b.u32(1).u32(4);                                                           // four empty cells
    b.u32(0).u32(4).u16(0xffff).zeros(20).zeros(4).u32(0xffffffff).u32(9).text("TREE.SPR", 50);
    b.u32(1).u32(1).u32(0);
    std::string error;
    const auto m = parse_iso_map(b.bytes, error);
    ASSERT_TRUE(m) << error;
    EXPECT_EQ(m->columns, 3);
    EXPECT_EQ(m->rows, 2);
    EXPECT_EQ(m->background, "berlin.tga");
    ASSERT_EQ(m->nodes[0].size(), 1u);
    EXPECT_EQ(m->nodes[0][0].x, 100);
    EXPECT_EQ(m->nodes[0][0].links[0], 3);
    ASSERT_EQ(m->tiles.size(), 1u);
    EXPECT_EQ(m->tiles[0].cell, 4);
    EXPECT_EQ(m->tiles[0].ground.sprite, -1);
    EXPECT_EQ(m->tiles[0].object.sprite, 9);
    EXPECT_EQ(m->tiles[0].object.name, "TREE.SPR");
    expect_robust(b.bytes, quiet(parse_iso_map));
}

TEST(Data, IsoStyle) {
    const auto file = Builder().text("back.tga", 30).u32(7).u32(8).u32(9).u32(10).u32(0xffffffff).bytes;
    std::string error;
    const auto s = parse_iso_style(file, error);
    ASSERT_TRUE(s) << error;
    EXPECT_EQ(s->cells, (std::vector<std::pair<int32_t, int32_t>>{{7, 8}, {9, 10}}));
    expect_robust(file, quiet(parse_iso_style));
}

TEST(Data, MediaHeaders) {
    const auto wave = Builder().text("RIFF", 4).u32(52).text("WAVE", 4).text("fmt ", 4).u32(16).u16(1).u16(2).u32(22050).u32(88200).u16(4).u16(16).text("junk", 4).u32(1).u16(0).text("data", 4).u32(8).zeros(8).bytes;
    std::string error;
    const auto w = parse_wave(wave, error);
    ASSERT_TRUE(w) << error;
    EXPECT_EQ(w->samples, 2u);
    EXPECT_EQ(w->data.size(), 8u);
    expect_robust(wave, quiet(parse_wave));

    const auto bink = Builder().text("BIKi", 4).u32(36).u32(50).zeros(8).u32(400).u32(200).u32(25).u32(1).u32(0).u32(1).bytes;
    const auto k = parse_bink(bink, error);
    ASSERT_TRUE(k) << error;
    EXPECT_EQ(k->width, 400);
    EXPECT_EQ(k->audio_tracks, 1u);
    expect_robust(bink, quiet(parse_bink));
}
} // namespace
} // namespace pc2::formats
