// Checks against the user's own installation; skipped without PC2_GAME_DIR.
#include <cstdlib>
#include "builder.h"
#include "formats/animation.h"
#include "formats/archive.h"
#include "formats/data.h"

namespace pc2::formats {
namespace {
TEST(GameData, EveryImageDecodesCompletely) {
    const char* dir = std::getenv("PC2_GAME_DIR");
    if (!dir) GTEST_SKIP() << "PC2_GAME_DIR is not set";
    std::string error;
    const auto game = GameArchives::open(dir, error);
    ASSERT_TRUE(game) << error;
    size_t sprites = 0, frames = 0;
    for (const auto& m : game->archives())
        for (const Entry& e : m.archive.entries()) {
            const Bytes data = m.archive.data(e);
            const auto check = [&](const PixelView& v, const Colors& c) {
                size_t used = 0;
                EXPECT_TRUE(decode(v, c, &used)) << e.name;
                EXPECT_EQ(used, v.data.size()) << e.name;
                EXPECT_NE(content_hash(v, c), 0u) << e.name;
            };
            if (e.name.ends_with(".spr")) {
                const auto s = parse_sprite(data, error);
                ASSERT_TRUE(s) << e.name << ": " << error;
                check(s->pixels, s->colors);
                ++sprites;
            } else if (e.name.ends_with(".ani")) {
                const auto a = parse_animation(data, error);
                ASSERT_TRUE(a) << e.name << ": " << error;
                for (const auto& f : a->frames) check(a->pixels(f), a->colors);
                frames += a->frames.size();
            }
        }
    EXPECT_GT(sprites, 0u);
    EXPECT_GT(frames, 0u);
}

TEST(GameData, MapIndexNamesExistingSprites) {
    const char* dir = std::getenv("PC2_GAME_DIR");
    if (!dir) GTEST_SKIP() << "PC2_GAME_DIR is not set";
    std::string error;
    const auto game = GameArchives::open(dir, error);
    ASSERT_TRUE(game) << error;
    const auto file = game->find(Container::Iso, "Isodaten.idx");
    ASSERT_TRUE(file);
    const auto index = parse_iso_index(file->data, error);
    ASSERT_TRUE(index) << error;
    for (const IsoSprite& s : *index) {
        const std::string stem = s.name.substr(0, s.name.find('.'));
        EXPECT_TRUE(game->find(Container::Iso, s.name)) << s.name;
        const std::pair<bool, const char*> companions[] = {{s.light, ".L.SPR"}, {s.shadow, ".S.SPR"}, {s.glow, ".M.SPR"}};
        for (const auto& [present, suffix] : companions) EXPECT_TRUE(!present || game->find(Container::Iso, stem + suffix)) << s.name << suffix;
        for (const IsoAnimation& a : s.animations) EXPECT_TRUE(game->find(Container::Iso, a.name)) << a.name;
    }
}
} // namespace
} // namespace pc2::formats
