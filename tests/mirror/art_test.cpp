#include <gtest/gtest.h>
#include <unistd.h>
#include <fstream>
#include "formats/png.h"
#include "mirror/art.h"

using namespace pc2;
namespace fs = std::filesystem;
namespace {
struct ArtTest : testing::Test {
    fs::path dir = fs::temp_directory_path() / ("pc2-art-" + std::to_string(getpid()) + testing::UnitTest::GetInstance()->current_test_info()->name());
    void SetUp() override { fs::create_directories(dir); }
    void TearDown() override { fs::remove_all(dir); }
    void index(const std::string& text) { std::ofstream(dir / "index.json") << text; }
};
} // namespace

TEST_F(ArtTest, LoadsListedFilesInTheBackground) {
    formats::Image image{2, 1, {0xff0000ffu, 0x8000ff00u}};
    std::string error;
    ASSERT_TRUE(formats::write_png(dir / "a.png", image, error)) << error;
    index(R"({"schema":1,"images":{"00000000000000ab":{"file":"a.png"},"00000000000000ac":{"file":"missing.png"}},
              "wide":{"000000000000000f":[{"file":"side.png","rect":[-100,0,100.5,600]},{"file":"bad.png"}]}})");
    std::mutex m;
    std::condition_variable cv;
    std::unordered_map<uint64_t, mirror::ArtPicture> got;
    mirror::Art art;
    ASSERT_TRUE(art.open(dir, [&](uint64_t k, mirror::ArtPicture i) { { std::lock_guard l(m); got[k] = std::move(i); } cv.notify_one(); }, error)) << error;
    ASSERT_TRUE(art.image(0xab));
    EXPECT_FALSE(art.image(0xad));
    art.request(1, *art.image(0xab), false);
    art.request(2, *art.image(0xac), false);
    std::unique_lock l(m);
    ASSERT_TRUE(cv.wait_for(l, std::chrono::seconds(10), [&] { return got.size() == 2; }));
    EXPECT_EQ(got[1].image.rgba, image.rgba); // straight alpha survives
    EXPECT_TRUE(got[2].image.rgba.empty());
    ASSERT_TRUE(art.wide(0xf));
    ASSERT_EQ(art.wide(0xf)->size(), 1u); // the entry without a rectangle is ignored
    EXPECT_FLOAT_EQ(art.wide(0xf)->front().x, -100);
    EXPECT_FLOAT_EQ(art.wide(0xf)->front().w, 100.5f);
}
TEST_F(ArtTest, RejectsPathsOutsideThePackAndUnknownSchemas) {
    std::string error;
    index(R"({"schema":1,"images":{"1":{"file":"../x.png"},"2":{"file":"/etc/x.png"},"3":{"file":7},"zz":{"file":"a.png"}}})");
    mirror::Art art;
    ASSERT_TRUE(art.open(dir, [](uint64_t, mirror::ArtPicture) {}, error));
    EXPECT_EQ(art.size(), 0u);
    for (const char* text : {R"({"schema":2})", "[]", "{", R"({"images":{}})"}) {
        index(text);
        mirror::Art other;
        EXPECT_FALSE(other.open(dir, [](uint64_t, mirror::ArtPicture) {}, error)) << text;
    }
}
TEST_F(ArtTest, ListsOnlyCompleteScenes) {
    index(R"({"schema":1,"scenes":{"good":[{"file":"a.png","base":"a1.png","rect":[-10,0,20,551]},{"file":"b.png","base":"b1.png","rect":[10,0,20,551]}],
              "no base":[{"file":"a.png","rect":[0,0,1,1]}],"outside":[{"file":"a.png","base":"../a.png","rect":[0,0,1,1]}],
              "one bad":[{"file":"a.png","base":"a1.png","rect":[0,0,1,1]},{"base":"b1.png","rect":[1,0,1,1]}],"odd":7}})");
    const auto scenes = mirror::read_scenes(dir);
    ASSERT_EQ(scenes.size(), 1u);
    ASSERT_EQ(scenes.at("good").size(), 2u);
    EXPECT_EQ(scenes.at("good")[1].base, "b1.png");
    EXPECT_FLOAT_EQ(scenes.at("good")[0].art.x, -10);
    EXPECT_TRUE(mirror::read_scenes(dir / "missing").empty());
}
TEST(GlyphHash, DependsOnCoverageNotOnRunSplitting) {
    const uint8_t a[] = {0, 2, 15, 7}, b[] = {0, 1, 0, 1, 15, 7}, c[] = {0, 2, 15, 8};
    size_t used = 0;
    const uint64_t h = mirror::glyph_hash(4, 1, a, sizeof a, &used);
    EXPECT_NE(h, 0u);
    EXPECT_EQ(used, sizeof a);
    EXPECT_EQ(h, mirror::glyph_hash(4, 1, b, sizeof b));
    EXPECT_NE(h, mirror::glyph_hash(4, 1, c, sizeof c));
    EXPECT_EQ(mirror::glyph_hash(4, 1, a, 3), 0u); // data ends early
}
TEST_F(ArtTest, ReadsSplitMenusAndSkipsUnusableOnes) {
    index(R"({"schema":1,"images":{"00000000000000ab":{"file":"a.png"}},"menus":{
              "00000000000000ab":{"split":596,"scene":[{"file":"s.png","rect":[-720,0,2240,600]}],"overlay":[{"file":"o.png","rect":[536,0,60,600]}],
                                  "replace":{"00000000000000ab":"b.png","00000000000000ac":"../outside.png"}},
              "00000000000000ad":{"split":596,"scene":[]},
              "00000000000000ae":{"split":900,"scene":[{"file":"s.png","rect":[0,0,1,1]}]}}})");
    std::string error;
    mirror::Art art;
    ASSERT_TRUE(art.open(dir, [](uint64_t, mirror::ArtPicture) {}, error)) << error;
    const mirror::MenuArt* m = art.menu(0xab);
    ASSERT_TRUE(m);
    EXPECT_EQ(m->split, 596);
    ASSERT_EQ(m->scene.size(), 1u);
    EXPECT_FLOAT_EQ(m->scene[0].x, -720);
    ASSERT_EQ(m->overlay.size(), 1u);
    ASSERT_TRUE(art.menu_image(0xab));
    EXPECT_EQ(*art.menu_image(0xab), "b.png");
    EXPECT_EQ(*art.image(0xab), "a.png"); // the ordinary layout keeps its own
    EXPECT_FALSE(art.menu_image(0xac));
    EXPECT_FALSE(art.menu(0xad));
    EXPECT_FALSE(art.menu(0xae));
}
