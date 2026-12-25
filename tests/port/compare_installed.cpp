#include "compare.h"
#include <cstdio>
#include <map>
#include "port/internal.h"

using namespace pc2;
using namespace pc2::live;

// A replacement that takes a wrong number of argument bytes off the stack goes unnoticed by compare(), because calls from native code
// restore the stack themselves. So this reads the number from the original: it is in the first return instruction of a function.
TEST(Installed, ArgumentBytesAreThoseOfTheOriginal) {
    const char* const game_dir = std::getenv("PC2_GAME_DIR");
    if (!game_dir) GTEST_SKIP() << "PC2_GAME_DIR is not set";
    const auto exe = resolve_nocase(game_dir, "fastfood2.exe");
    ASSERT_TRUE(exe);
    FILE* const pipe = popen(("objdump -d -M intel --no-show-raw-insn '" + exe->string() + "' 2>/dev/null").c_str(), "r");
    std::map<uint32_t, uint32_t> returns;
    for (char line[256]; std::fgets(line, sizeof line, pipe);) {
        uint32_t at = 0, bytes = 0;
        char word[16] = {};
        const int n = std::sscanf(line, " %x: %15s %x", &at, word, &bytes);
        if (n >= 2 && std::string_view(word) == "ret") returns[at] = n == 3 ? bytes : 0;
    }
    if (pclose(pipe) != 0 || returns.empty()) GTEST_SKIP() << "objdump is not available";

    const auto dir = std::filesystem::temp_directory_path() / ("pc2-installed-" + std::to_string(getpid()));
    std::filesystem::create_directories(dir);
    auto* const game = new Game;
    ASSERT_TRUE(game->start(game_dir, dir)) << game->error;
    EXPECT_GT(port::installed().size(), 100u);
    for (const port::Installed& f : port::installed()) {
        const auto it = returns.lower_bound(f.function);
        ASSERT_NE(it, returns.end());
        EXPECT_EQ(f.arg_bytes, it->second) << std::hex << f.function << " " << f.name;
        EXPECT_EQ(guest::ref<uint8_t>(f.function), 0xe9) << std::hex << f.function << " " << f.name << " was not installed: other bytes than expected";
    }
    std::cout << port::installed().size() << " functions checked\n";
    std::error_code ignored;                        // the game still runs and may write there
    std::filesystem::remove_all(dir, ignored);
}
