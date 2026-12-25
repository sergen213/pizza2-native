#include <gtest/gtest.h>
#include <ctime>
#include "win32/internal.h"

// The game seeds its random numbers with this time. When it began with the program, every start had nearly the same chance.
TEST(Time, BeginsWithTheComputer) {
    timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    const int64_t computer = (t.tv_sec * 1000LL + t.tv_nsec / 1'000'000) % (1LL << 30);
    EXPECT_NEAR(double(pc2::win32::now_ms()), double(computer + 60'000), 1000);
}
