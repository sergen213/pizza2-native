#include "compare.h"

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
