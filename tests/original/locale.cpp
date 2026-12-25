// Text services for the C library of the original.
#include "system.h"
#include <algorithm>

namespace pc2::win32 {
namespace {
uint32_t upper(uint32_t c) {
    if (c < 0x80) return c >= 'a' && c <= 'z' ? c - 32 : c;
    if (c >= 0xe0 && c <= 0xfe && c != 0xf7) return c - 32;
    switch (c) { case 0xff: return 0x178; case 0x161: return 0x160; case 0x153: return 0x152; case 0x17e: return 0x17d; default: return c; }
}
uint32_t lower(uint32_t c) {
    if (c < 0x80) return c >= 'A' && c <= 'Z' ? c + 32 : c;
    if (c >= 0xc0 && c <= 0xde && c != 0xd7) return c + 32;
    switch (c) { case 0x178: return 0xff; case 0x160: return 0x161; case 0x152: return 0x153; case 0x17d: return 0x17e; default: return c; }
}
uint16_t ctype1(uint32_t c) { // CT_CTYPE1 bits
    uint16_t t = 0;
    const bool letter_upper = lower(c) != c, letter_lower = upper(c) != c || c == 0xdf;
    if (letter_upper) t |= 0x101;
    if (letter_lower) t |= 0x102;
    if (c >= '0' && c <= '9') t |= 4 | 0x80;
    if ((c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')) t |= 0x80;
    if (c == ' ' || (c >= 9 && c <= 13) || c == 0xa0) t |= 8;
    if (c == ' ' || c == '\t' || c == 0xa0) t |= 0x40;
    if (c < 0x20 || (c >= 0x7f && c < 0xa0)) t |= 0x20;
    if (!t && c > 0x20) t |= 0x10;
    return t;
}
template <class C> uint32_t length(const C* s, int32_t n) { if (n >= 0) return uint32_t(n); uint32_t i = 0; while (s[i]) ++i; return i + 1; }

uint32_t GetACP() { return 1252; }
uint32_t GetOEMCP() { return 850; }
uint32_t GetCPInfo(uint32_t, uint8_t* info) { std::memset(info, 0, 20); info[0] = 1; info[4] = '?'; return 1; }
uint32_t MultiByteToWideChar(uint32_t, uint32_t, const uint8_t* s, int32_t n, uint16_t* out, int32_t room) {
    const uint32_t len = length(s, n);
    if (!room) return len;
    if (uint32_t(room) < len) { set_last_error(122); return 0; }
    for (uint32_t i = 0; i < len; ++i) out[i] = wide(s[i]);
    return len;
}
uint32_t WideCharToMultiByte(uint32_t, uint32_t, const uint16_t* s, int32_t n, uint8_t* out, int32_t room, const char* fallback, uint32_t* used) {
    const uint32_t len = length(s, n);
    if (used) *used = 0;
    if (!room) return len;
    if (uint32_t(room) < len) { set_last_error(122); return 0; }
    for (uint32_t i = 0; i < len; ++i) {
        int c = narrow(s[i]);
        if (c < 0) { c = fallback ? *fallback : '?'; if (used) *used = 1; }
        out[i] = uint8_t(c);
    }
    return len;
}
uint32_t GetStringTypeA(uint32_t, uint32_t type, const uint8_t* s, int32_t n, uint16_t* out) { const uint32_t len = length(s, n); for (uint32_t i = 0; i < len; ++i) out[i] = type == 1 ? ctype1(wide(s[i])) : 0; return 1; }
uint32_t GetStringTypeW(uint32_t type, const uint16_t* s, int32_t n, uint16_t* out) { const uint32_t len = length(s, n); for (uint32_t i = 0; i < len; ++i) out[i] = type == 1 ? ctype1(s[i]) : 0; return 1; }
uint32_t map_case(uint32_t flags, uint32_t c) { return flags & 0x200 ? upper(c) : flags & 0x100 ? lower(c) : c; }
uint32_t LCMapStringA(uint32_t, uint32_t flags, const uint8_t* s, int32_t n, uint8_t* out, int32_t room) {
    const uint32_t len = length(s, n);
    if (!room) return len;
    if (uint32_t(room) < len) { set_last_error(122); return 0; }
    for (uint32_t i = 0; i < len; ++i) { const int c = narrow(map_case(flags, wide(s[i]))); out[i] = c < 0 ? s[i] : uint8_t(c); }
    return len;
}
uint32_t LCMapStringW(uint32_t, uint32_t flags, const uint16_t* s, int32_t n, uint16_t* out, int32_t room) {
    const uint32_t len = length(s, n);
    if (!room) return len;
    if (uint32_t(room) < len) { set_last_error(122); return 0; }
    for (uint32_t i = 0; i < len; ++i) out[i] = uint16_t(map_case(flags, s[i]));
    return len;
}
template <class C> uint32_t compare(uint32_t flags, const C* a, int32_t na, const C* b, int32_t nb, auto widen) {
    const uint32_t la = na < 0 ? length(a, na) - 1 : uint32_t(na), lb = nb < 0 ? length(b, nb) - 1 : uint32_t(nb);
    // Case-insensitive order first, lower case before upper case as the tie-break, like NLS word order for plain letters.
    int tie = 0;
    for (uint32_t i = 0; i < std::min(la, lb); ++i) {
        const uint32_t x = widen(a[i]), y = widen(b[i]);
        if (lower(x) != lower(y)) return lower(x) < lower(y) ? 1 : 3;
        if (x != y && !tie) tie = lower(x) == x ? 1 : 3;
    }
    if (la != lb) return la < lb ? 1 : 3;
    return tie && !(flags & 1) ? uint32_t(tie) : 2;
}
uint32_t CompareStringA(uint32_t, uint32_t f, const uint8_t* a, int32_t na, const uint8_t* b, int32_t nb) { return compare(f, a, na, b, nb, [](uint8_t c) { return uint32_t(wide(c)); }); }
uint32_t CompareStringW(uint32_t, uint32_t f, const uint16_t* a, int32_t na, const uint16_t* b, int32_t nb) { return compare(f, a, na, b, nb, [](uint16_t c) { return uint32_t(c); }); }

} // namespace

void register_locale() {
    constexpr const char* k = "kernel32";
    PC2_EXPORT(k, GetACP); PC2_EXPORT(k, GetOEMCP); PC2_EXPORT(k, GetCPInfo); PC2_EXPORT(k, MultiByteToWideChar); PC2_EXPORT(k, WideCharToMultiByte);
    PC2_EXPORT(k, GetStringTypeA); PC2_EXPORT(k, GetStringTypeW); PC2_EXPORT(k, LCMapStringA); PC2_EXPORT(k, LCMapStringW);
    PC2_EXPORT(k, CompareStringA); PC2_EXPORT(k, CompareStringW);
}
} // namespace pc2::win32
