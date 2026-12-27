#pragma once
// Reading one row of data that is stored in runs, see Image.
#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstring>
#include <emmintrin.h>

namespace pc2::sim {
// How many of the first pixels have a coverage, each a byte that is not 0 and one for its colour. A row can end the data before `most` of them.
#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
constexpr bool kReadsBehindData = false;
#else
constexpr bool kReadsBehindData = true;                         // but only to the end of the same page of memory
#endif
inline int32_t covered_pixels(const uint8_t* at, int32_t most) {
    constexpr int32_t kAtOnce = 8;
    constexpr uintptr_t kPage = 4096;
    int32_t count = 0;
    while (count < most) {
        if (kReadsBehindData && most - count >= kAtOnce && (reinterpret_cast<uintptr_t>(at) & (kPage - 1)) <= kPage - sizeof(__m128i)) {
            const __m128i pixels = _mm_loadu_si128(reinterpret_cast<const __m128i*>(at));
            constexpr unsigned kLevels = 0x5555;
            if (const unsigned gaps = unsigned(_mm_movemask_epi8(_mm_cmpeq_epi8(pixels, _mm_setzero_si128()))) & kLevels) return count + std::countr_zero(gaps) / 2;
            count += kAtOnce;
            at += sizeof pixels;
        } else if (*at) { ++count; at += 2; }
        else break;
    }
    return count;
}

template <class Unit, bool kCovers> class RowReader {
public:
    static constexpr int kStep = kCovers ? 2 : 1;               // units of a visible pixel
    RowReader(const Unit* at, Unit key) : at_(at), key_(key) {}

    int32_t x() const { return x_; }
    const Unit* at() const { return at_; }
    void skip_to(int32_t to) {                                  // may end behind it, after a run
        if constexpr (sizeof(Unit) == 1 && !kCovers) return read_groups_to(to, [](int32_t, const Unit*, int32_t) {});
        if constexpr (sizeof(Unit) == 1 && kCovers) while (x_ < to) {
            if (!*at_) { x_ += at_[1]; at_ += 2; continue; }
            const int32_t count = covered_pixels(at_, to - x_);
            x_ += count;
            at_ += kStep * count;
        }
        while (x_ < to) {
            if (*at_ == key_) { x_ += at_[1]; at_ += 2; }
            else { ++x_; at_ += kStep; }
        }
    }
    // Calls visible(x, unit) for the visible pixels up to a column.
    template <class Visible> void read_to(int32_t to, Visible&& visible) {
        const Unit* at = at_;
        int32_t x = x_;
        while (x < to) {
            if (*at == key_) { x += at[1]; at += 2; }
            else { visible(x, at); ++x; at += kStep; }
        }
        at_ = at;
        x_ = x;
    }
    // The same for groups of visible pixels side by side: visible(x, first unit, count). Only for bytes without coverage.
    template <class Visible> void read_groups_to(int32_t to, Visible&& visible) {
        static_assert(sizeof(Unit) == 1 && !kCovers);
        constexpr int32_t kShort = 8;                           // a search in one go is worth it for longer ones
        while (x_ < to) {
            if (*at_ == key_) { x_ += at_[1]; at_ += 2; continue; }
            const int32_t most = to - x_;
            int32_t count = 1;
            while (count < most && count < kShort && at_[count] != key_) ++count;
            if (count == kShort && count < most) {
                const void* const end = std::memchr(at_ + count, key_, size_t(most - count));
                count = end ? int32_t(static_cast<const Unit*>(end) - at_) : most;
            }
            visible(x_, at_, count);
            at_ += count;
            x_ += count;
        }
    }
    const Unit* end(int32_t width) { skip_to(width); return at_; } // the next row
private:
    const Unit* at_;
    int32_t x_ = 0;
    Unit key_;
};
} // namespace pc2::sim
