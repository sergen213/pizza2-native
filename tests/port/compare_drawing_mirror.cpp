// The mirror (src/mirror) hooks the drawing functions, draws everything a second time and compares every frame with the game's picture.
// A native function that calls another one behind the back of a hook shows up here as a difference.
#include "compare.h"
#include "mirror/mirror.h"

using namespace pc2;
using namespace pc2::live;
namespace {
class MirrorCompare : public Compare {
protected:
    void SetUp() override {
        if (!std::getenv("PC2_GAME_DIR")) GTEST_SKIP() << "PC2_GAME_DIR is not set";
        dir = std::filesystem::temp_directory_path() / ("pc2-port-" + std::to_string(getpid()));
        std::filesystem::create_directories(dir);
        game = new Game;                            // the game as it is; with PC2_ORIGINAL the original program and only its code
        if (std::getenv("PC2_ORIGINAL")) game->start_game = [](const auto& o, auto& host, auto& e) { return original_program::start_game(o, false, host, e); };
        game->settings.art = Art::Enhanced;
        ASSERT_TRUE(game->start(std::getenv("PC2_GAME_DIR"), dir)) << game->error;
        ASSERT_TRUE(game->to_menu());
    }
};
} // namespace

TEST_F(MirrorCompare, SeesEverythingNativeCodeDraws) {
    ASSERT_NO_FATAL_FAILURE(load("third-quarter.piz")); // menus and windows on the way
    for (const int zoom : {0, 1, 2, 0}) {
        ref<int32_t>(Game::object() + 0x2da0) = zoom;
        game->pause(1000);
        win32::post_mouse_move(300, 300);
        game->pause(50);
        win32::post_mouse_button(win32::Button::Right, true, 300, 300);
        for (int i = 0; i < 100; ++i) { win32::post_mouse_move(300 + i, 300 + i / 2); game->pause(5); }
        win32::post_mouse_button(win32::Button::Right, false, 400, 350);
        game->pause(500);
    }
    const mirror::Stats s = mirror::recorder_stats();
    std::printf("%lu frames, %lu views of maps, %lu draws, %lu differences\n", s.frames, s.iso_frames, s.draws, s.fallbacks);
    EXPECT_GT(s.iso_frames, 100u);
    EXPECT_GT(s.draws, 10'000u);
    // With original code it is the same: the game forgets the last pixels in the rows of a mark of 7 pixels on the small map, the mirror does not.
    EXPECT_LE(s.fallbacks, 8u) << s.mismatch;
}
