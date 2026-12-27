// What the user pays to make trouble for a competitor. The page of a restaurant and the one about annoyances show the same prices.
#pragma once
#include <cstdint>

namespace pc2::sim {
// Trouble for a competitor. What a punk asks is for each percent; talent lowers their number, ten without any.
constexpr int32_t kHarassing = 10'000, kPainting = 50'000, kSmallVermin = 5'000, kLargeVermin = 10'000;    // small: rats, or a stink bomb
constexpr int32_t kPunkPercent = 10, kVerminPercentForTalent = 30;                                          // of the victim: 30 percent more for each point
// For a policeman or an official; the talent of a politician makes it cheaper.
constexpr int32_t official_price(int32_t politician) { return (100 - 3 * politician) * 1000 / 100; }
} // namespace pc2::sim
