// What the game needs of its system, with the parts that are shipped and nothing else: everything of tests/original would hide what is missing.
#include <ctime>
#include <filesystem>
#include <gtest/gtest.h>
#include "app/session.h"
#include "live_game.h"
#include "port/bind.h"
#include "port/startup.h"
#include "port/system.h"
#include "win32/internal.h"

using namespace pc2;
namespace fs = std::filesystem;
namespace {
class System : public testing::Test {
protected:
    static inline fs::path dir;
    static void SetUpTestSuite() {
        dir = fs::temp_directory_path() / ("pc2-system-" + std::to_string(getpid()));
        fs::create_directories(dir / "game");
        fs::create_directories(dir / "saves");
        static live::Host host;
        app::SessionOptions o;
        o.settings.game_dir = dir / "game";
        o.save_dir = dir / "saves";
        o.paths.config = dir;
        std::string error;
        ASSERT_TRUE(app::open_system(o, host, error)) << error;
        ASSERT_TRUE(port::begin(error)) << error;
    }
    static void TearDownTestSuite() { std::error_code ec; fs::remove_all(dir, ec); }
};
} // namespace

// Nothing that the game calls can be outside of this list: see port/system.h.
TEST_F(System, HasEveryFunctionThatTheGameCalls) {
    for (const port::Import& i : port::kImports) {
        EXPECT_NE(guest::find_export(i.library, i.name), 0u) << i.library << " " << i.name;
        EXPECT_EQ(guest::ref<guest::addr>(i.slot), guest::find_export(i.library, i.name)) << i.name;
    }
}
// The game seeds its random numbers with this time. When it began with the program, every start had nearly the same chance.
TEST_F(System, TimeBeginsWithTheComputer) {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    const int64_t computer = (t.tv_sec * 1000LL + t.tv_nsec / 1'000'000) % (1LL << 30);
    EXPECT_NEAR(double(win32::now_ms()), double(computer + 60'000), 1000);
}
