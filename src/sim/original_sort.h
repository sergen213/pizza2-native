#pragma once
#include <span>
#include <utility>

namespace pc2::sim {
// Sorts exactly like qsort() of the original's C library (Visual C++ 6). It matters where equal elements end up.
// before(a, b): negative, 0 or positive, as for qsort().
template <class T, class Compare> void original_sort(std::span<T> v, const Compare& compare) {
    constexpr size_t kShort = 8;
    while (v.size() > kShort) {
        std::swap(v[v.size() / 2], v[0]);
        size_t low = 0, high = v.size();
        for (;;) {
            do ++low; while (low < v.size() && compare(v[low], v[0]) <= 0);
            do --high; while (high > 0 && compare(v[high], v[0]) >= 0);
            if (high < low) break;
            std::swap(v[low], v[high]);
        }
        std::swap(v[0], v[high]);
        // The smaller part first: this shows when the comparison itself is random.
        const std::span<T> before = v.first(high), after = v.subspan(low);
        const bool after_first = before.size() >= after.size();
        original_sort(after_first ? after : before, compare);
        v = after_first ? before : after;
    }
    for (; v.size() > 1; v = v.first(v.size() - 1)) {
        size_t most = 0;
        for (size_t i = 1; i < v.size(); ++i) if (compare(v[i], v[most]) > 0) most = i;
        std::swap(v[most], v.back());
    }
}
} // namespace pc2::sim
