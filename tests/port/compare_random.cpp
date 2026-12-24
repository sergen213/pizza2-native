#include "compare.h"
#include "sim/host.h"

using namespace pc2;
using namespace pc2::live;
namespace { class RandomCompare : public Compare {}; }

TEST_F(RandomCompare, SameNumbers) {
    constexpr guest::addr kSeed = 0x54f0d5, kNext = 0x54f0e2, kInRange = 0x4034d0;
    constexpr std::pair<int32_t, uint32_t> kRanges[] = {{0, 0}, {0, 1}, {0, 7}, {1, 100}, {0, 32766}, {0, 32767}, {5, 1'000'000}, {0, 0x7fffffff},
                                                        {0, 0xffffffff}, {-5, 5}, {-20, uint32_t(-10)}, {10, 3}};
    int checks = 0, errors = 0;
    const auto check = [&](uint32_t original, uint32_t native) { ++checks; errors += original != native; };
    on_guest([&] {
        EXPECT_EQ(sim::host().random_state(), sim::Random::kFirstState); // a new thread
        uint32_t state = sim::Random::kFirstState;
        sim::Random r(state);
        for (int i = 0; i < 1000; ++i) check(guest::call(kNext), uint32_t(r.next()));
        EXPECT_EQ(sim::host().random_state(), state);
        for (const uint32_t seed : {0u, 1u, 12345u, 0x7fffffffu, 0xffffffffu}) {
            guest::call(kSeed, {seed});
            state = seed;
            for (int i = 0; i < 2000; ++i)
                for (const auto& [low, high] : kRanges) check(guest::call(kInRange, {uint32_t(low), high}), r.in_range(low, high));
        }
    });
    EXPECT_EQ(checks, 1000 + 5 * 2000 * 12);
    EXPECT_EQ(errors, 0);
}
