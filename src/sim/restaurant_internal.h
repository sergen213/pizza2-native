#pragma once
// Helpers of the restaurant_*.cpp files.
#include <algorithm>
#include "sim/restaurant.h"

namespace pc2::sim {
inline RestaurantPorts& ports() { return restaurant_ports(); }
inline Game& game() { return ports().game(); }
inline Company& company_of(Restaurant& r) { return *game().company(r.company()); }
inline Player& player_of(Company& c) { return *game().player(c.player()); }
inline bool is_users(Restaurant& r) { return r.company() == game().user_company(); }
inline int percent(int v) { return std::clamp(v, 0, 100); }
inline int truncated(double v) { return int(v); }
inline int rounded(float v) { return v < 0 ? int(v - 0.5) : int(v + 0.5); }     // away from zero
// The number of days that have a place in the chart.
inline int charted_days() { return std::min<int>(game().clock().days, Restaurant::kChartDays); }
inline bool matches(int wanted, int i) { return wanted == i || wanted == kAll; }
} // namespace pc2::sim
