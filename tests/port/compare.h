#pragma once
// The original functions decide what is right. Two ways to ask them, both in the user's own program:
//  - call the original and the native function with the same inputs and compare the results (Compare::on_guest);
//  - compare(): two copies of the whole running game start from the same state; one runs the original function, the other the
//    native one; then results and all memory of the game are compared.
// One session per process; every test runs in its own.
#include "live_game.h"
#include "original.h"
#include <cstring>
#include <functional>
#include <optional>
#include <gtest/gtest.h>
#include <string>
#include <unistd.h>
#include <vector>

namespace pc2::live {
struct Difference { guest::addr at; uint32_t original, native; std::string where; };
struct Comparison {
    enum class Outcome { Equal, Different, OriginalFailed, NativeFailed, NoStart } outcome = Outcome::NoStart;
    uint32_t original_result = 0, native_result = 0;
    size_t different_bytes = 0;
    size_t unset_fields = 0;                        // that were ignored because of CompareOptions::unset
    std::vector<Difference> differences;            // the first ones, by dword
    std::string sounds;                             // the first one that was not the same
    std::string crash;                              // where a copy crashed, when it did
    explicit operator bool() const { return outcome == Outcome::Equal; }
};
std::ostream& operator<<(std::ostream&, const Comparison&);
struct InnerFunction { guest::addr at; uint32_t arg_bytes, prologue_bytes; }; // a method with stack arguments; see guest::hook
struct CompareOptions {
    std::vector<std::pair<guest::addr, uint32_t>> ignore;  // address, bytes; only with a stated reason
    int timeout_ms = 20'000;
    // Fields that the original never sets keep whatever lay on the caller's stack before. With this they are found and ignored: the original
    // runs against itself, called from other stack depths over other leftovers. Functions that the original calls and that have the same
    // habit are named here; the leftovers before each of their calls change too. An empty list: only the function itself.
    std::optional<std::vector<InnerFunction>> unset{};
};
// Call it on a guest thread. The time does not move in the copies. The calling thread's stack is not compared.
// Everything the functions do stays in the copies, except files. The sounds that they play are only written down, and compared: sound_recorder.h.
Comparison compare(const std::function<uint32_t()>& original, const std::function<uint32_t()>& native, const CompareOptions& = {});

// Making a slider writes C:\test.spr, a leftover of the authors that the native code does not have. This takes it out of the original.
inline void skip_test_sprite() {
    constexpr uint8_t kPastIt[] = {0x89, 0x44, 0x24, 0x64, 0x8b, 0x4c, 0x24, 0x14, 0xeb, 0x2e};
    std::memcpy(guest::ptr(0x52a71c), kPastIt, sizeof kPastIt);
}

class Compare : public testing::Test {
protected:
    static inline Game* game;
    std::filesystem::path dir;
    void SetUp() override;                          // main menu, original code only; skips without PC2_GAME_DIR
    void TearDown() override;
    // A running game: Berlin on the first morning, or a save from PC2_SAVE_DIR (default: saves-reference beside the game).
    void new_game();
    void load(const std::string& save);             // "third-quarter.piz"
    static void on_guest(const std::function<void()>&);  // on a new guest thread; returns when it is done
    static void replace(guest::addr function, guest::Handler, uint32_t arg_bytes); // for recorders; the original is gone
};
void put_recorders_back();                          // after native functions were installed over them
} // namespace pc2::live
