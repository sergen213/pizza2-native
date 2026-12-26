// Code page 1252, dates and times as text. The game's data uses Western European characters, one byte each.
#include "win32/internal.h"
#include <ctime>

namespace pc2::win32 {
namespace {
constexpr uint16_t kHigh[32] = {0x20ac, 0x81, 0x201a, 0x0192, 0x201e, 0x2026, 0x2020, 0x2021, 0x02c6, 0x2030, 0x0160, 0x2039, 0x0152, 0x8d, 0x017d, 0x8f,
                                0x90, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014, 0x02dc, 0x2122, 0x0161, 0x203a, 0x0153, 0x9d, 0x017e, 0x0178};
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

uint16_t wide(uint8_t c) { return c >= 0x80 && c < 0xa0 ? kHigh[c - 0x80] : c; }
int narrow(uint32_t w) {
    if (w < 0x80 || (w >= 0xa0 && w < 0x100)) return int(w);
    for (int i = 0; i < 32; ++i) if (kHigh[i] == w) return 0x80 + i;
    return -1;
}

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

void export_text() { PC2_EXPORT("kernel32", GetDateFormatA); PC2_EXPORT("kernel32", GetTimeFormatA); }
} // namespace pc2::win32
