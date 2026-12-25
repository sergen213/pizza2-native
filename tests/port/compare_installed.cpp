#include "compare.h"
#include <algorithm>
#include <cstdio>
#include <map>
#include "port/internal.h"

using namespace pc2;
using namespace pc2::live;

// A replacement that takes a wrong number of argument bytes off the stack goes unnoticed by compare(), because calls from native code
// restore the stack themselves. So this reads the number from the original: it is in the first return instruction of a function,
// or of the function before it that it jumps to at its end.
TEST(Installed, ArgumentBytesAreThoseOfTheOriginal) {
    const char* const game_dir = std::getenv("PC2_GAME_DIR");
    if (!game_dir) GTEST_SKIP() << "PC2_GAME_DIR is not set";
    const auto exe = resolve_nocase(game_dir, "fastfood2.exe");
    ASSERT_TRUE(exe);
    FILE* const pipe = popen(("objdump -d -M intel --no-show-raw-insn '" + exe->string() + "' 2>/dev/null").c_str(), "r");
    std::map<uint32_t, uint32_t> returns, jumps;
    std::pair<uint32_t, uint32_t> last_jump{};
    for (char line[256]; std::fgets(line, sizeof line, pipe);) {
        uint32_t at = 0, bytes = 0;
        char word[16] = {};
        const int n = std::sscanf(line, " %x: %15s %x", &at, word, &bytes);
        if (n >= 2 && std::string_view(word) == "ret") returns[at] = n == 3 ? bytes : 0;
        if (last_jump.first && std::string_view(word) == "nop") jumps.insert(last_jump);     // the end of a function: only padding follows
        last_jump = n == 3 && std::string_view(word) == "jmp" && bytes >= 0x401000 ? std::pair(at, bytes) : std::pair(0u, 0u);
    }
    if (pclose(pipe) != 0 || returns.empty()) GTEST_SKIP() << "objdump is not available";

    const auto dir = std::filesystem::temp_directory_path() / ("pc2-installed-" + std::to_string(getpid()));
    std::filesystem::create_directories(dir);
    auto* const game = new Game;
    ASSERT_TRUE(game->start(game_dir, dir)) << game->error;
    EXPECT_GT(port::installed().size(), 100u);
    for (const port::Installed& f : port::installed()) {
        auto it = returns.lower_bound(f.function);
        if (const auto jump = std::ranges::find_if(jumps.lower_bound(f.function), jumps.end(), [&](const auto& j) { return j.second < f.function; });
            jump != jumps.end() && it != returns.end() && jump->first < it->first) it = returns.lower_bound(jump->second);
        ASSERT_NE(it, returns.end());
        EXPECT_EQ(f.arg_bytes, it->second) << std::hex << f.function << " " << f.name;
        EXPECT_EQ(guest::ref<uint8_t>(f.function), 0xe9) << std::hex << f.function << " " << f.name << " was not installed: other bytes than expected";
    }
    std::cout << port::installed().size() << " functions checked\n";
    std::error_code ignored;                        // the game still runs and may write there
    std::filesystem::remove_all(dir, ignored);
}
