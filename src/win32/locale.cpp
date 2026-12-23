// Code page 1252 text services. The game is a single-byte ANSI program; its data uses Western European characters.
#include "win32/internal.h"
#include <algorithm>
#include <cwctype>
#include <ctime>

namespace pc2::win32 {
namespace {
constexpr uint16_t kHigh[32] = {0x20ac, 0x81, 0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021, 0x02c6, 0x2030, 0x0160, 0x2039, 0x0152, 0x8d, 0x017d, 0x8f,
                                0x90, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014, 0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0x9d, 0x017e, 0x0178};
uint16_t wide(uint8_t c) { return c >= 0x80 && c < 0xa0 ? kHigh[c - 0x80] : c; }
int narrow(uint32_t w) {
    if (w < 0x80 || (w >= 0xa0 && w < 0x100)) return int(w);
    for (int i = 0; i < 32; ++i) if (kHigh[i] == w) return 0x80 + i;
    return -1;
}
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

struct SystemTime { uint16_t year, month, weekday, day, hour, minute, second, ms; };
constexpr const char* kDays[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
constexpr const char* kMonths[] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
std::string format_time(const SystemTime* st, std::string_view f) {
    SystemTime now;
    if (!st) {
        const time_t t = time(nullptr);
        tm v; localtime_r(&t, &v);
        now = {uint16_t(v.tm_year + 1900), uint16_t(v.tm_mon + 1), uint16_t(v.tm_wday), uint16_t(v.tm_mday), uint16_t(v.tm_hour), uint16_t(v.tm_min), uint16_t(v.tm_sec), 0};
        st = &now;
    }
    std::string out;
    const auto num = [&](int v, size_t width) { out += width > 1 ? std::format("{:02}", v) : std::to_string(v); };
    for (size_t i = 0; i < f.size();) {
        if (f[i] == '\'') { for (++i; i < f.size() && f[i] != '\''; ++i) out += f[i]; ++i; continue; }
        size_t n = 1;
        while (i + n < f.size() && f[i + n] == f[i]) ++n;
        const int h12 = st->hour % 12 ? st->hour % 12 : 12;
        switch (f[i]) {
        case 'd': if (n >= 3) out += std::string(kDays[st->weekday % 7]).substr(0, n == 3 ? 3 : 99); else num(st->day, n); break;
        case 'M': if (n >= 3) out += std::string(kMonths[(st->month + 11) % 12]).substr(0, n == 3 ? 3 : 99); else num(st->month, n); break;
        case 'y': if (n >= 3) out += std::to_string(st->year); else num(st->year % 100, n); break;
        case 'H': num(st->hour, n); break;
        case 'h': num(h12, n); break;
        case 'm': num(st->minute, n); break;
        case 's': num(st->second, n); break;
        case 't': out += std::string(st->hour < 12 ? "AM" : "PM").substr(0, n); break;
        default: out.append(n, f[i]);
        }
        i += n;
    }
    return out;
}
uint32_t give(const std::string& s, char* out, int32_t room) {
    if (!room) return uint32_t(s.size() + 1);
    if (size_t(room) <= s.size()) { set_last_error(122); return 0; }
    std::memcpy(out, s.c_str(), s.size() + 1);
    return uint32_t(s.size() + 1);
}
uint32_t GetDateFormatA(uint32_t, uint32_t flags, const SystemTime* t, const char* f, char* out, int32_t room) { return give(format_time(t, f ? f : flags & 2 ? "dddd, MMMM dd, yyyy" : "yyyy-MM-dd"), out, room); }
uint32_t GetTimeFormatA(uint32_t, uint32_t flags, const SystemTime* t, const char* f, char* out, int32_t room) { return give(format_time(t, f ? f : flags & 3 ? "HH:mm" : "HH:mm:ss"), out, room); }
} // namespace

std::string to_utf8(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (const char ch : s) {
        const uint32_t c = wide(uint8_t(ch));
        if (c < 0x80) out += char(c);
        else if (c < 0x800) { out += char(0xc0 | c >> 6); out += char(0x80 | (c & 63)); }
        else { out += char(0xe0 | c >> 12); out += char(0x80 | (c >> 6 & 63)); out += char(0x80 | (c & 63)); }
    }
    return out;
}
std::string to_cp1252(std::string_view s) {
    std::string out;
    for (size_t i = 0; i < s.size();) {
        const uint8_t b = uint8_t(s[i]);
        const int n = b < 0x80 ? 1 : b >= 0xf0 ? 4 : b >= 0xe0 ? 3 : b >= 0xc0 ? 2 : 1;
        uint32_t c = n == 1 ? b : b & (0xff >> (n + 1));
        for (int k = 1; k < n && i + size_t(k) < s.size(); ++k) c = c << 6 | (uint8_t(s[i + size_t(k)]) & 63);
        i += size_t(n);
        // Turkish letters without a 1252 code keep their base letter so names stay readable.
        switch (c) { case 0x11f: c = 'g'; break; case 0x11e: c = 'G'; break; case 0x131: c = 'i'; break; case 0x130: c = 'I'; break; case 0x15f: c = 's'; break; case 0x15e: c = 'S'; break; }
        if (const int v = narrow(c); v >= 0) out += char(v);
    }
    return out;
}

void register_locale() {
    constexpr const char* k = "kernel32";
    PC2_EXPORT(k, GetACP); PC2_EXPORT(k, GetOEMCP); PC2_EXPORT(k, GetCPInfo); PC2_EXPORT(k, MultiByteToWideChar); PC2_EXPORT(k, WideCharToMultiByte);
    PC2_EXPORT(k, GetStringTypeA); PC2_EXPORT(k, GetStringTypeW); PC2_EXPORT(k, LCMapStringA); PC2_EXPORT(k, LCMapStringW);
    PC2_EXPORT(k, CompareStringA); PC2_EXPORT(k, CompareStringW); PC2_EXPORT(k, GetDateFormatA); PC2_EXPORT(k, GetTimeFormatA);
}
} // namespace pc2::win32
