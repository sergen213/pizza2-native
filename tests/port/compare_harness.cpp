#include "compare.h"
#include <cstring>

using namespace pc2;
using namespace pc2::live;
namespace { class HarnessCompare : public Compare {}; }

// compare() is only worth something if a function of a running game equals itself: nothing else may differ between the copies.
TEST_F(HarnessCompare, APersonTickOfARunningGameEqualsItself) {
    ASSERT_NO_FATAL_FAILURE(load("third-quarter.piz"));
    on_guest([] {
        const auto tick = [] { for (int i = 0; i < 50; ++i) guest::thiscall(0x488c00, Game::object()); return 0u; }; // all people, one step each
        const Comparison same = compare(tick, tick);
        EXPECT_TRUE(same) << same;
        const Comparison less = compare(tick, [] { return 0u; });
        EXPECT_EQ(less.outcome, Comparison::Outcome::Different) << less;
        EXPECT_GT(less.different_bytes, 100u) << less;
    });
}
// What is left in memory that nobody owns does not count. The same bytes in a block that is in use do, and so do lost blocks.
TEST_F(HarnessCompare, OnlyOwnedMemoryCounts) {
    ASSERT_NO_FATAL_FAILURE(load("third-quarter.piz"));
    on_guest([] {
        const auto script = [](uint32_t value, bool frees) {
            return [=] {
                constexpr uint32_t kBytes = 0x50, kField = 0x18;
                const guest::addr block = guest::call(0x54e221, {kBytes});
                std::memset(guest::ptr(block), 0, kBytes);
                guest::ref<uint32_t>(block + kField) = value;
                if (frees) guest::call(0x54dd78, {block});
                return 0u;
            };
        };
        const Comparison unowned = compare(script(1, true), script(2, true));
        EXPECT_TRUE(unowned) << unowned;
        const Comparison owned = compare(script(1, false), script(2, false));
        EXPECT_EQ(owned.outcome, Comparison::Outcome::Different) << owned;
        EXPECT_EQ(owned.different_bytes, 1u) << owned;
        const Comparison lost = compare(script(1, true), script(1, false));
        EXPECT_EQ(lost.outcome, Comparison::Outcome::Different) << lost;
    });
}
