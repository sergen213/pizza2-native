// Pixel-exact versions of the game's 16-bit blitters (0x53a780, 0x53b300, 0x53b8f0, 0x5358d0) for a 565 display.
#include "mirror/internal.h"
#include <algorithm>
#include <cstring>
#include "sim/mixing.h"

namespace pc2::mirror {
namespace {

uint16_t opaque_565(uint32_t c555) { return uint16_t((c555 & 0x7fe0) << 1 | (c555 & 0x1f)); }
uint16_t blend(uint16_t d, uint16_t s555, int level) {
    const int8_t* t = sim::kPartOfDifference[size_t(level)].data() + 31;
    const int r = d >> 11, g = d >> 6 & 31, b = d & 31; // the game drops the sixth green bit
    return uint16_t(((r + t[(s555 >> 10 & 31) - r]) * 32 + g + t[(s555 >> 5 & 31) - g]) * 64 + b + t[(s555 & 31) - b]);
}
template <class T> T load(const uint8_t* p) { T v; std::memcpy(&v, p, sizeof v); return v; }

template <class T> bool decode_units(Image& m) {
    const uint8_t *p = m.bytes.data(), *const end = p + m.bytes.size();
    const bool alpha = m.flags & formats::kAlpha;
    const T key = T(m.key);
    const auto color = [&](uint32_t c) { return sizeof(T) == 1 ? m.palette[c & 255] : uint16_t(c); };
    for (int y = 0; y < m.h; ++y)
        for (int x = 0; x < m.w;) {
            if (size_t(end - p) < sizeof(T) * (alpha ? 2 : 1)) return false;
            const T first = load<T>(p);
            p += sizeof(T);
            if (alpha ? first == 0 : first == key) {
                if (size_t(end - p) < sizeof(T)) return false;
                x += load<T>(p);
                p += sizeof(T);
                continue;
            }
            const size_t i = size_t(y) * size_t(m.w) + size_t(x++);
            if (!alpha) { m.px[i] = color(first); m.level[i] = 15; continue; }
            const int level = std::min((sizeof(T) == 1 ? first : first >> 8) >> 2, 15);
            const uint16_t c = color(load<T>(p));
            p += sizeof(T);
            m.px[i] = level == 15 ? opaque_565(c) : c;
            m.level[i] = uint8_t(level);
        }
    return true;
}
bool decode_glyph(Image& m) {
    const uint8_t *p = m.bytes.data(), *const end = p + m.bytes.size();
    for (int y = 0; y < m.h; ++y)
        for (int x = 0; x < m.w;) {
            if (p == end) return false;
            if (const uint8_t n = *p++) m.level[size_t(y * m.w + x++)] = std::min<uint8_t>(n, 15);
            else { if (p == end) return false; x += *p++; }
        }
    return true;
}
} // namespace

uint32_t rgba_565(uint16_t v) {
    const uint32_t r = v >> 11, g = v >> 5 & 63, b = v & 31;
    const auto wide = [](uint32_t c, uint32_t max) { return (c * 255 + max / 2) / max; };
    return wide(r, 31) | wide(g, 63) << 8 | wide(b, 31) << 16 | 0xff000000u;
}

void decode(Image& m) {
    if (m.decoded) return;
    m.decoded = true;
    const size_t n = size_t(m.w) * size_t(m.h);
    const bool runs = m.flags & (formats::kAlpha | formats::kRle);
    if (m.glyph) {
        m.level.assign(n, 0);
        if (decode_glyph(m)) m.hash = glyph_hash(m.w, m.h, m.bytes.data(), m.bytes.size());
    } else {
        m.px.assign(n, 0);
        bool ok = true;
        if (runs) {
            m.level.assign(n, 0);
            ok = m.bpp == 8 ? decode_units<uint8_t>(m) : decode_units<uint16_t>(m);
        } else {
            const bool keyed = m.flags & formats::kKeyed;
            ok = m.bytes.size() >= n * (m.bpp / 8);
            if (ok && m.bpp == 8) for (size_t i = 0; i < n; ++i) m.px[i] = m.palette[m.bytes[i]];
            else if (ok) std::memcpy(m.px.data(), m.bytes.data(), n * 2);
            if (ok && keyed) {
                m.level.resize(n);
                if (m.bpp == 8) for (size_t i = 0; i < n; ++i) m.level[i] = m.bytes[i] == uint8_t(m.key) ? 0 : 15;
                else for (size_t i = 0; i < n; ++i) m.level[i] = m.px[i] == m.key ? 0 : 15;
            }
        }
        if (ok) {
            formats::Colors colors;
            colors.table = m.palette.data();
            colors.table_is_565 = m.palette_565;
            colors.pixels_are_565 = !(m.flags & formats::kAlpha);
            const formats::PixelView view{m.flags, m.bpp, m.w, m.h, m.key, m.bytes};
            m.hash = formats::content_hash(view, colors);
            if (m.recolour >= 0) { formats::Colors plain; plain.bgr = m.bgr; m.plain_hash = formats::content_hash(view, plain); }
        }
        if (!m.level.empty() && std::all_of(m.level.begin(), m.level.end(), [](uint8_t l) { return l == 15; })) m.level.clear();
        m.opaque = m.level.empty();
    }
    std::vector<uint8_t>().swap(m.bytes);
    m.texture = m.hash ? m.hash : uint64_t(reinterpret_cast<uintptr_t>(&m)) | 1ull << 63;
}

template <class Pixel> static void clipped(const View& d, int w, int h, int x, int y, Box clip, Pixel&& pixel) {
    const Box b = Box{x, y, x + w, y + h} & clip & Box{0, 0, d.w, d.h};
    if (b.empty()) return;
    for (int yy = b.t; yy < b.b; ++yy) {
        uint16_t* to = d.px + size_t(yy) * size_t(d.pitch) + b.l;
        size_t i = size_t(yy - y) * size_t(w) + size_t(b.l - x);
        for (int n = b.w(); n; --n, ++to, ++i) pixel(*to, i);
    }
}
// Unpacked 8-bit pixels: the game draws up to an address that can be divided by four, and then groups of four. When not even one group is left, it
// forgets the rest of the row (sim/image.cpp). The marks on the small map are so narrow that it happens to them.
static void draw_small_pixels(const View& d, const Image& m, int x, int y, Box clip) {
    const Box b = Box{x, y, x + m.w, y + m.h} & clip & Box{0, 0, d.w, d.h};
    for (int yy = b.t; yy < b.b && b.l < b.r; ++yy) {
        uint16_t* const to = d.px + size_t(yy) * size_t(d.pitch) + b.l;
        const size_t from = size_t(yy - y) * size_t(m.w) + size_t(b.l - x);
        const int before = std::min(int(-(m.guest + uint32_t(from)) & 3), b.w()), n = b.w() - before < 4 ? before : b.w();
        for (int i = 0; i < n; ++i) if (m.opaque || m.level[from + size_t(i)]) to[i] = m.px[from + size_t(i)];
    }
}
void draw_image(const View& d, const Image& m, int x, int y, Box clip) {
    if (!m.hash) return;
    if (m.sprite && m.bpp == 8 && !(m.flags & (formats::kAlpha | formats::kRle))) return draw_small_pixels(d, m, x, y, clip);
    if (m.opaque) return draw_pixels(d, m.px.data(), m.w, m.h, m.w, x, y, clip, -1);
    clipped(d, m.w, m.h, x, y, clip, [&](uint16_t& to, size_t i) {
        if (const int l = m.level[i]) to = l == 15 ? m.px[i] : blend(to, m.px[i], l);
    });
}
void draw_glyph(const View& d, const Image& m, int x, int y, Box clip, uint16_t color, uint16_t tint) {
    if (!m.hash) return;
    clipped(d, m.w, m.h, x, y, clip, [&](uint16_t& to, size_t i) {
        if (const int l = m.level[i]) to = l == 15 ? color : blend(to, tint, l);
    });
}
void draw_fill(const View& d, Box b, uint16_t color) {
    b = b & Box{0, 0, d.w, d.h};
    for (int y = b.t; y < b.b && b.l < b.r; ++y) std::fill_n(d.px + size_t(y) * size_t(d.pitch) + b.l, b.w(), color);
}
void draw_pixels(const View& d, const uint16_t* px, int w, int h, int pitch, int x, int y, Box clip, int key) {
    const Box b = Box{x, y, x + w, y + h} & clip & Box{0, 0, d.w, d.h};
    if (b.empty()) return;
    for (int yy = b.t; yy < b.b; ++yy) {
        uint16_t* to = d.px + size_t(yy) * size_t(d.pitch) + b.l;
        const uint16_t* from = px + size_t(yy - y) * size_t(pitch) + (b.l - x);
        if (key < 0) std::memmove(to, from, size_t(b.w()) * 2);
        else for (int i = 0; i < b.w(); ++i) if (from[i] != key) to[i] = from[i];
    }
}

void draw_iso(const View& d, const Image& m, int x, int y, int zoom, Cmd::Op mode) {
    if (!m.hash) return;
    const int step = 1 << zoom, up = step - 1;
    const int x0 = std::max(0, (x + up) >> zoom), x1 = std::min(d.w, (x + m.w + up) >> zoom);
    const int y0 = std::max(0, (y + up) >> zoom), y1 = std::min(d.h, (y + m.h + up) >> zoom);
    const auto draw = [&](uint16_t* to, size_t i, int n) {
        for (; n > 0; --n, ++to, i += size_t(step)) {
            const int l = m.level[i];
            if (l) *to = l == 15 ? m.px[i] : blend(*to, m.px[i], l);
        }
    };
    for (int yy = y0; yy < y1; ++yy) {
        uint16_t* to = d.px + size_t(yy) * size_t(d.pitch) + x0;
        size_t i = size_t((yy << zoom) - y) * size_t(m.w) + size_t((x0 << zoom) - x);
        int n = x1 - x0;
        if (mode == Cmd::Draw && !m.opaque) {   // nearly all; most neighbours are covered completely or not at all
            constexpr int kGroup = 8;
            constexpr uint64_t kCovered = 0x0f0f0f0f0f0f0f0f;
            if (zoom == 0) for (; n >= kGroup; n -= kGroup, to += kGroup, i += kGroup) {
                const auto levels = load<uint64_t>(m.level.data() + i);
                if (levels == kCovered) std::memcpy(to, m.px.data() + i, kGroup * sizeof *to);
                else if (levels) draw(to, i, kGroup);
            }
            draw(to, i, n);
            continue;
        }
        for (; n > 0; --n, ++to, i += size_t(step)) {
            const int l = m.opaque ? 15 : m.level[i];
            if (!l || (mode == Cmd::Reveal && *to != 0xffff)) continue;
            *to = mode == Cmd::Marker ? uint16_t(0xffff) : l == 15 ? m.px[i] : blend(*to, m.px[i], l);
        }
    }
}

std::vector<Box> differences(const View& a, const uint16_t* b, int b_pitch, Box ignore) {
    constexpr int T = 16;
    std::vector<Box> out;
    size_t above = 0; // boxes of the previous tile row start here
    for (int ty = 0; ty < a.h; ty += T) {
        const int y1 = std::min(ty + T, a.h);
        const size_t row_start = out.size();
        bool any = false;
        for (int y = ty; y < y1 && !any; ++y) any = std::memcmp(a.px + size_t(y) * size_t(a.pitch), b + size_t(y) * size_t(b_pitch), size_t(a.w) * 2) != 0;
        if (any)
            for (int tx = 0; tx < a.w; tx += T) {
                const int x1 = std::min(tx + T, a.w);
                bool differs = false;
                for (int y = ty; y < y1 && !differs; ++y)
                    for (int x = tx; x < x1; ++x)
                        if (a.px[size_t(y) * size_t(a.pitch) + size_t(x)] != b[size_t(y) * size_t(b_pitch) + size_t(x)]
                            && !(x >= ignore.l && x < ignore.r && y >= ignore.t && y < ignore.b)) { differs = true; break; }
                if (!differs) continue;
                if (out.size() > row_start && out.back().r == tx) out.back().r = x1;
                else out.push_back({tx, ty, x1, y1});
            }
        // Join with equal spans directly above.
        const size_t row_end = out.size();
        std::vector<Box> keep;
        for (size_t i = row_start; i < row_end; ++i) {
            bool joined = false;
            for (size_t j = above; j < row_start; ++j)
                if (out[j].b == ty && out[j].l == out[i].l && out[j].r == out[i].r) { out[j].b = y1; joined = true; break; }
            if (!joined) keep.push_back(out[i]);
        }
        out.resize(row_start);
        out.insert(out.end(), keep.begin(), keep.end());
        above = 0;
    }
    return out;
}
} // namespace pc2::mirror
