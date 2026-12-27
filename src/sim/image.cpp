// Drawing on surfaces of 16-bit pixels.
#include "sim/image.h"
#include <cstring>
#include "sim/mixing.h"
#include "sim/runs.h"
#include "sim/sprite.h"
#include "sim/surface.h"

namespace pc2::sim {
namespace {
// The part of a picture that lies within the clip of a surface.
struct Part {
    int32_t left, top, width, height;               // left and top: hidden columns and rows of the picture
    uint16_t* to;
    int32_t to_row;
    Part(Surface& s, int32_t x, int32_t y, int32_t picture_width, int32_t picture_height)
        : left(std::max(s.clip_left() - x, 0)), top(std::max(s.clip_top() - y, 0)),
          width(std::min(x + picture_width, s.clip_right()) - x - left), height(std::min(y + picture_height, s.clip_bottom()) - y - top),
          to(s.pixels().get() + (y + top) * s.row() + x + left), to_row(s.row()) {}
    explicit operator bool() const { return width > 0 && height > 0; }
};

template <class Unit, bool kCovers, class Put> void draw_runs(const Part& p, const Unit* from, int32_t width, Unit key, Put&& put) {
    for (int32_t y = 0; y < p.top; ++y) from = RowReader<Unit, kCovers>(from, key).end(width);
    uint16_t* to = p.to - p.left;
    for (int32_t y = 0; y < p.height; ++y, to += p.to_row) {
        RowReader<Unit, kCovers> row(from, key);
        row.skip_to(p.left);
        row.read_to(p.left + p.width, [&](int32_t x, const Unit* unit) { put(to[x], unit); });
        from = row.end(width);
    }
}
void draw_plain(const Part& p, const uint16_t* from, int32_t from_row, const uint16_t* key) {
    from += p.top * from_row + p.left;
    uint16_t* to = p.to;
    for (int32_t y = 0; y < p.height; ++y, from += from_row, to += p.to_row) {
        if (!key) { std::memcpy(to, from, size_t(p.width) * sizeof *to); continue; }
        for (int32_t x = 0, invisible = *key; x < p.width; ++x) if (from[x] != invisible) to[x] = from[x];
    }
}
void draw_plain(const Part& p, const uint8_t* from, int32_t from_row, const uint16_t* colours, const uint8_t* key) {
    from += p.top * from_row + p.left;
    uint16_t* to = p.to;
    for (int32_t y = 0; y < p.height; ++y, from += from_row, to += p.to_row) {
        // The original draws up to an address that can be divided by four, and then groups of four pixels. When not even one group is left,
        // it forgets what remains.
        const int32_t before = std::min(int32_t(-address_of(from) & 3), p.width), width = p.width - before < 4 ? before : p.width;
        for (int32_t x = 0; x < width; ++x) if (!key || from[x] != *key) to[x] = colours[from[x]];
    }
}
} // namespace

void Image::draw(Surface& s, const uint8_t* data, const uint16_t* colours, int32_t x, int32_t y, int32_t width_bytes, int32_t height) {
    if (!data || !s.pixels()) return;
    if (has_position()) { x += left(); y += top(); }
    const int32_t width = is_wide() ? width_bytes >> 1 : width_bytes;
    const Part part(s, x, y, width, height);
    if (!part) return;
    const auto* const wide = reinterpret_cast<const uint16_t*>(data);
    if (flags() & kCoverage) {
        const auto put = [](uint16_t& to, uint8_t covers, uint16_t colour) { to = covers == kOpaque ? from_555(colour) : mixed(to, colour, covers >> 2); };
        if (is_wide()) draw_runs<uint16_t, true>(part, wide, width, 0, [&](uint16_t& to, const uint16_t* p) { put(to, uint8_t(p[0] >> 8), p[1]); });
        else draw_runs<uint8_t, true>(part, data, width, 0, [&](uint16_t& to, const uint8_t* p) { put(to, p[0], colours[p[1]]); });
    } else if (flags() & kRuns) {
        if (is_wide()) draw_runs<uint16_t, false>(part, wide, width, uint16_t(key()), [](uint16_t& to, const uint16_t* p) { to = *p; });
        else draw_runs<uint8_t, false>(part, data, width, uint8_t(key()), [&](uint16_t& to, const uint8_t* p) { to = colours[*p]; });
    } else {
        const auto wide_key = uint16_t(key());
        const auto small_key = uint8_t(key());
        const bool keyed = flags() & kKeyed;
        if (is_wide()) draw_plain(part, wide, width, keyed ? &wide_key : nullptr);
        else draw_plain(part, data, width, colours, keyed ? &small_key : nullptr);
    }
}

void Sprite::darken(Surface& s, int32_t x, int32_t y) {
    load();
    if (!s.pixels() || !data() || !(flags() & kRuns) || is_wide()) return;
    x += position().x;
    y += position().y;
    const auto invisible_light = uint8_t(invisible());
    const int32_t width = row_width(), first = std::max(s.clip_left() - x, 0), last = std::min(width, s.clip_right() - x),
        last_row = std::min(int32_t(rows()), s.clip_bottom() - y);
    if (first >= last) return;
    const uint8_t* from = data().get();
    for (int32_t row = 0; row < last_row; ++row) {
        RowReader<uint8_t, false> reader(from, invisible_light);
        if (y + row >= s.clip_top()) {
            uint8_t* const to = reinterpret_cast<uint8_t*>(s.pixels().get()) + (y + row) * s.row() + x;
            reader.skip_to(first);
            reader.read_to(last, [&](int32_t column, const uint8_t* light) { to[column] = std::min(to[column], *light); });
        }
        from = reader.end(width);
    }
}

namespace {
// Whether there is a visible pixel at x, y. A click directly behind a run counts as one into the run, except for 16-bit data without coverage.
template <class Unit, bool kCovers> bool pixel_in_runs(const Unit* at, int32_t key, int32_t width, int32_t height, int32_t x, int32_t y, uint32_t* value) {
    constexpr int32_t kBehind = sizeof(Unit) == 2 && !kCovers ? 0 : 1;
    for (int32_t row = 0; row < height; ++row)
        for (int32_t column = 0; column < width;) {
            const bool visible = int32_t(*at) != key;
            if (row == y && column == x) {
                if (value) *value = *at;
                return visible;
            }
            if (visible) { ++column; at += kCovers ? 2 : 1; continue; }
            column += at[1];
            at += 2;
            if (row == y && x < column + kBehind) return false;
        }
    return false;
}
} // namespace
bool Image::pixel(const uint8_t* data, int32_t x, int32_t y, uint32_t* value) {
    if (has_position()) { x -= left(); y -= top(); }
    if (x < 0 || y < 0 || x >= row_bytes() || y >= rows()) return false; // of 16-bit data also the right half passes, and is in the next row
    const auto* const wide = reinterpret_cast<const uint16_t*>(data);
    const bool keyed = flags() & kKeyed;
    if (keyed && flags() & (kRuns | kCoverage)) {
        if (flags() & kCoverage)
            return is_wide() ? pixel_in_runs<uint16_t, true>(wide, 0, row_width(), rows(), x, y, value) : pixel_in_runs<uint8_t,
                true>(data, 0, row_bytes(), rows(), x, y, value);
        return is_wide() ? pixel_in_runs<uint16_t, false>(wide, key(), row_width(), rows(), x, y, value) : pixel_in_runs<uint8_t,
            false>(data, key(), row_bytes(), rows(), x, y, value);
    }
    if (!keyed && !value) return true;
    const uint32_t colour = is_wide() ? wide[y * row_width() + x] : data[y * row_bytes() + x];
    if (value) *value = colour;
    return !keyed || int32_t(colour) != key();
}
void Image::capture(Surface& s, uint8_t* data, int32_t x, int32_t y) {
    if (flags() & kRuns || bits_per_pixel() != 16 || !s.pixels()) return;
    const int32_t first = std::max(-y, 0), last = std::min(int32_t(rows()), s.height() - y); // rows on the surface
    if (last - first != rows()) std::memset(data, uint8_t(key()), size_t(row_bytes()) * size_t(rows()));
    // Not limited on the right: what lies there belongs to the next row.
    const int32_t hidden = std::max(-x, 0), bytes = row_bytes() - 2 * hidden;
    if (bytes <= 0) return;
    for (int32_t row = first; row < last; ++row)
        std::memcpy(data + row * row_bytes() + 2 * hidden, s.pixels().get() + (y + row) * s.row() + x + hidden, size_t(bytes));
}
} // namespace pc2::sim
