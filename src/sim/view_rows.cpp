#include "sim/view_rows.h"
#include <algorithm>
#include <cstring>
#include <tmmintrin.h>

namespace pc2::sim {
namespace {
// ---- one pixel after the other --------------------------------------------------------------------------------------
uint16_t darkened(ViewPixel p, int32_t pattern) {
    // A light that the pattern takes below 0 becomes very bright; the game has no lights as dark as that.
    constexpr uint32_t kChannels = 31u << 22 | 31u << 11 | 31u;
    const uint32_t light = (uint32_t(std::min(p.light + pattern, 255)) & 255) >> 3;
    // Green moves up by 16 bits. So every channel has room for its product, and one multiplication does all three.
    const uint32_t darker = ((p.colour | uint32_t(p.colour) << 16) & kChannels) * light >> 5 & kChannels;
    return uint16_t(darker | darker >> 16);
}

// ---- eight at a time ----------------------------------------------------------------------------------------------------
const bool g_has_ssse3 = __builtin_cpu_supports("ssse3");
constexpr int32_t kAtOnce = 8;
struct Eight { __m128i colours, lights; };              // 16 bits each

// Of 24 bytes; not one more is read.
[[gnu::target("ssse3"), gnu::always_inline]] inline Eight load_eight(const ViewPixel* from) {
    const auto* const bytes = reinterpret_cast<const char*>(from);
    const __m128i first = _mm_loadu_si128(reinterpret_cast<const __m128i*>(bytes)), last = _mm_loadu_si128(reinterpret_cast<const __m128i*>(bytes + 8));
    const __m128i colours = _mm_or_si128(_mm_shuffle_epi8(first, _mm_setr_epi8(0, 1, 3, 4, 6, 7, 9, 10, -1, -1, -1, -1, -1, -1, -1, -1)),
        _mm_shuffle_epi8(last, _mm_setr_epi8(-1, -1, -1, -1, -1, -1, -1, -1, 4, 5, 7, 8, 10, 11, 13, 14)));
    const __m128i lights = _mm_or_si128(_mm_shuffle_epi8(first, _mm_setr_epi8(2, -1, 5, -1, 8, -1, 11, -1, -1, -1, -1, -1, -1, -1, -1, -1)),
        _mm_shuffle_epi8(last, _mm_setr_epi8(-1, -1, -1, -1, -1, -1, -1, -1, 6, -1, 9, -1, 12, -1, 15, -1)));
    return {colours, lights};
}
// Every second or fourth of them. Up to seven bytes behind the last one are read.
template <int32_t kStep> [[gnu::target("ssse3"), gnu::always_inline]] inline Eight load_eight_of(const ViewPixel* from) {
    if constexpr (kStep == 1) return load_eight(from);
    else {
        constexpr char kNext = char(kStep * sizeof(ViewPixel));
        const auto two = [&](int32_t i) { // two colours, and then their lights
            return _mm_loadu_si128(reinterpret_cast<const __m128i*>(from + i * 2 * kStep));
        };
        const __m128i order = _mm_setr_epi8(0, 1, kNext, kNext + 1, 2, -1, kNext + 2, -1, -1, -1, -1, -1, -1, -1, -1, -1);
        const __m128i first = _mm_unpacklo_epi32(_mm_shuffle_epi8(two(0), order), _mm_shuffle_epi8(two(1), order));
        const __m128i last = _mm_unpacklo_epi32(_mm_shuffle_epi8(two(2), order), _mm_shuffle_epi8(two(3), order));
        return {_mm_unpacklo_epi64(first, last), _mm_unpackhi_epi64(first, last)};
    }
}
constexpr int32_t last_eight(int32_t step, int32_t count) { return count - kAtOnce - (step == 1 ? 0 : 2); }
template <int32_t kStep> [[gnu::target("ssse3")]] int32_t darken_eights(const ViewPixel* from, int32_t count, const int8_t (&pattern)[4], uint16_t* to) {
    const __m128i added = _mm_setr_epi16(pattern[0], pattern[1], pattern[2], pattern[3], pattern[0], pattern[1], pattern[2], pattern[3]);
    const __m128i most = _mm_set1_epi16(255), five = _mm_set1_epi16(31);
    int32_t i = 0;
    for (; i <= last_eight(kStep, count); i += kAtOnce) {
        const Eight p = load_eight_of<kStep>(from + i * kStep);
        const __m128i light = _mm_srli_epi16(_mm_and_si128(_mm_min_epi16(_mm_add_epi16(p.lights, added), most), most), 3);
        const auto channel = [&](__m128i c) { return _mm_srli_epi16(_mm_mullo_epi16(_mm_and_si128(c, five), light), 5); };
        const __m128i red = channel(_mm_srli_epi16(p.colours, 11)), green = channel(_mm_srli_epi16(p.colours, 6)), blue = channel(p.colours);
        _mm_storeu_si128(reinterpret_cast<__m128i*>(to + i), _mm_or_si128(_mm_or_si128(_mm_slli_epi16(red, 11), _mm_slli_epi16(green, 6)), blue));
    }
    return i;
}
template <int32_t kStep> [[gnu::target("ssse3")]] int32_t split_eights(const ViewPixel* from, int32_t count, uint16_t* colours, uint8_t* lights) {
    int32_t i = 0;
    for (; i <= last_eight(kStep, count); i += kAtOnce) {
        const Eight p = load_eight_of<kStep>(from + i * kStep);
        _mm_storeu_si128(reinterpret_cast<__m128i*>(colours + i), p.colours);
        _mm_storel_epi64(reinterpret_cast<__m128i*>(lights + i), _mm_packus_epi16(p.lights, p.lights));
    }
    return i;
}
} // namespace

void put_view_pixels(ViewPixel* to, const uint8_t* numbers, int32_t count, const uint16_t* colours, uint8_t light) {
    const uint64_t l = light;
    for (; count >= 4; count -= 4, numbers += 4, to += 4) {
        const uint64_t third = colours[numbers[2]];
        const uint64_t first = colours[numbers[0]] | l << 16 | uint64_t(colours[numbers[1]]) << 24 | l << 40 | third << 48;
        const auto last = uint32_t(l | uint32_t(colours[numbers[3]]) << 8 | l << 24);
        std::memcpy(to, &first, sizeof first);
        std::memcpy(reinterpret_cast<char*>(to) + sizeof first, &last, sizeof last);
    }
    for (int32_t i = 0; i < count; ++i) to[i] = {colours[numbers[i]], light};
}
void darken_view_row(const ViewPixel* from, int32_t step, int32_t count, const int8_t (&pattern)[4], uint16_t* to) {
    int32_t i = 0;
    if (g_has_ssse3) i = step == 1 ? darken_eights<1>(from, count, pattern, to) : step == 2 ? darken_eights<2>(from, count, pattern, to) : darken_eights<4>(from, count, pattern, to);
    for (; i < count; ++i) to[i] = darkened(from[i * step], pattern[i & 3]);
}
void split_view_row(const ViewPixel* from, int32_t step, int32_t count, uint16_t* colours, uint8_t* lights) {
    int32_t i = 0;
    if (g_has_ssse3) i = step == 1 ? split_eights<1>(from, count, colours, lights) : step == 2 ? split_eights<2>(from, count, colours, lights) : split_eights<4>(from, count, colours, lights);
    for (; i < count; ++i) {
        colours[i] = from[i * step].colour;
        lights[i] = from[i * step].light;
    }
}
} // namespace pc2::sim
