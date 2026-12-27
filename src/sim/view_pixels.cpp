// Drawing in the view of a map: a colour and a light for every pixel. At the end compose() mixes both.
#include <array>
#include <cstddef>
#include <utility>
#include "sim/image.h"
#include "sim/mixing.h"
#include "sim/picture.h"
#include "sim/runs.h"
#include "sim/sprite.h"
#include "sim/surface.h"
#include "sim/view_rows.h"

namespace pc2::sim {
namespace {
ViewPixel* view_row(Surface& s, int32_t y) { return reinterpret_cast<ViewPixel*>(reinterpret_cast<std::byte*>(s.pixels().get()) + y * s.row()); }

// Calls draw(row in the view, row of the picture) and in it use(from, to) for the changed parts of a row.
template <class Use> void for_changed(const ChangedArea::Span* s, int32_t left, int32_t right, Use&& use) {
    for (; uint16_t(s->left) != uint16_t(ChangedArea::Span::kNone); ++s) {
        if (s->right <= left) continue;
        if (s->left >= right) return;
        use(std::max(int32_t(s->left), left), std::min(int32_t(s->right), right));
    }
}
// The part of a picture inside of the view, whose size is that of the changed area.
struct Part {
    int32_t x, y, left, right, top, bottom;         // position, and what is visible, in the view
    Part(ChangedArea& c, int32_t px, int32_t py, int32_t width, int32_t height)
        : x(px), y(py), left(std::max(px, 0)), right(std::min(px + width, c.width())), top(std::max(py, 0)), bottom(std::min(py + height, c.height())) {}
    explicit operator bool() const { return left < right && top < bottom; }
};
// Calls put(first pixel in the view, its column, first unit of the picture, count) for the visible pixels side by side.
template <bool kCovers, class Put> void draw_runs(Surface& s, ChangedArea& changed, const Part& p, const uint8_t* from, int32_t width, uint8_t key, Put&& put) {
    using Row = RowReader<uint8_t, kCovers>;
    for (int32_t y = p.y; y < p.top; ++y) from = Row(from, key).end(width);
    for (int32_t y = p.top; y < p.bottom; ++y) {
        ViewPixel* const to = view_row(s, y);
        Row row(from, key);
        int32_t done = p.left;
        for_changed(changed.line(y), p.left, p.right, [&](int32_t left, int32_t right) {
            if (left < done) row = {from, key};     // the parts are not always in order
            done = right;
            row.skip_to(left - p.x);
            row.read_groups_to(right - p.x, [&](int32_t x, const uint8_t* units, int32_t count) { put(to + p.x + x, p.x + x, units, count); });
        });
        if (y + 1 < p.bottom) from = row.end(width);
    }
}
} // namespace

void Image::draw_in_view(Surface& s, ChangedArea& changed, const uint8_t* data, const uint16_t* colours, int32_t x, int32_t y, uint8_t light) {
    if (bits_per_pixel() != 8) return;
    if (has_position()) { x += left(); y += top(); }
    const int32_t width = row_bytes(), step = seen_columns;
    const Part part(changed, x, y, width, rows());
    if (!part) return;
    const auto invisible = uint8_t(key());
    if (flags() & kRuns && flags() & kCoverage) {
        draw_runs<true>(s, changed, part, data, width, 0, [&](ViewPixel* to, int32_t column, const uint8_t* units, int32_t count) {
            for (int32_t i = -column & (step - 1); i < count; i += step) {
                const uint8_t covers = units[2 * i];
                const uint16_t colour = colours[units[2 * i + 1]];
                to[i] = {covers == kOpaque ? from_555(colour) : mixed(to[i].colour, colour, covers >> 2), light};
            }
        });
    } else if (flags() & kRuns) {                   // most of a town
        draw_runs<false>(s, changed, part, data, width, invisible, [&](ViewPixel* to, int32_t column, const uint8_t* units, int32_t count) {
            if (step == 1) put_view_pixels(to, units, count, colours, light);
            else put_seen_view_pixels(to, units, count, colours, light, column, step);
        });
    } else {
        for (int32_t line = part.top; line < part.bottom; ++line) {
            const uint8_t* const from = data + (line - y) * width - x;
            ViewPixel* const to = view_row(s, line);
            for_changed(changed.line(line), part.left, part.right, [&](int32_t from_x, int32_t to_x) {
                for (int32_t i = from_x; i < to_x; ++i) if (from[i] != invisible) to[i] = {colours[from[i]], light};
            });
        }
    }
}
void Image::light_up(Surface& s, ChangedArea& changed, const uint8_t* data, int32_t x, int32_t y) {
    if (bits_per_pixel() != 8) return;
    if (has_position()) { x += left(); y += top(); }
    const Part part(changed, x, y, row_bytes(), rows());
    if (part) draw_runs<false>(s, changed, part, data, row_bytes(), uint8_t(key()), [](ViewPixel* to, int32_t, const uint8_t* units, int32_t count) {
        for (int32_t i = 0; i < count; ++i) to[i].light = std::max(to[i].light, units[i]);
    });
}

// ---- people ----------------------------------------------------------------------------------------------------
namespace {
// Draws the edge of what has lost its marks. Pixels are visited from left to right and from top to bottom, so an edge on the right or below is
// only known when the next pixel is reached.
class OutlineDrawer {
public:
    explicit OutlineDrawer(uint16_t colour) : colour_(colour) {}
    void begin_row() { column_ = 0; inside_ = false; }
    void end_row() { leave(); }
    void visible(ViewPixel& to) {
        ViewPixel*& above = above_[column_++];
        if (to.colour == Image::kMark) last_ = nullptr;
        else {
            last_ = &to;
            if (!above || !inside_) to.colour = colour_;
        }
        above = &to;
        inside_ = true;
    }
    void invisible(int32_t count) {
        leave();
        for (const size_t end = std::min(column_ + size_t(count), above_.size()); column_ < end; ++column_) {
            ViewPixel* const above = std::exchange(above_[column_], nullptr);
            if (above && above->colour != Image::kMark) above->colour = colour_;
        }
    }
private:
    void leave() {
        if (ViewPixel* const edge = inside_ ? std::exchange(last_, nullptr) : nullptr) edge->colour = colour_;
        inside_ = false;
    }
    const uint16_t colour_;
    // The pixel above, in every column; null where nothing is visible. A row that begins inside of a run counts its columns from the end of the
    // run, so on the left edge of the view the pixels above are not quite the right ones.
    std::array<ViewPixel*, 512> above_{};
    size_t column_ = 0;
    ViewPixel* last_ = nullptr;                     // the one before, unless it is a mark
    bool inside_ = false;
};
} // namespace
void Image::draw_figure(Surface& s, const uint8_t* data, const uint16_t* colours, int32_t x, int32_t y, Figure way, uint16_t outline) {
    if (!data || !s.pixels()) return;
    if (has_position()) { x += left(); y += top(); }
    const int32_t width = row_width(), first = std::max(s.clip_left() - x, 0), last = std::min(width, s.clip_right() - x);
    const int32_t first_row = std::max(s.clip_top() - y, 0), last_row = std::min(int32_t(rows()), s.clip_bottom() - y);
    if (first >= last || first_row >= last_row) return;
    const auto invisible = uint8_t(key());
    using Row = RowReader<uint8_t, false>;
    for (int32_t row = 0; row < first_row; ++row) data = Row(data, invisible).end(width);
    const auto draw = [&](auto&& put) {
        for (int32_t row = first_row; row < last_row; ++row) {
            Row reader(data, invisible);
            ViewPixel* const to = view_row(s, y + row) + x;
            reader.skip_to(first);
            reader.read_to(last, [&](int32_t column, const uint8_t* p) { put(to[column], *p); });
            data = reader.end(width);
        }
    };
    switch (way) {
    case Figure::Shadow: return draw([](ViewPixel& to, uint8_t p) { if (to.colour != kMark && to.light > p) to.light = p; });
    case Figure::Plain: return draw([&](ViewPixel& to, uint8_t p) { to.colour = colours[p]; });
    case Figure::Mark: return draw([](ViewPixel& to, uint8_t) { to.colour = kMark; });
    case Figure::InMarks: return draw([&](ViewPixel& to, uint8_t p) { if (to.colour == kMark) to.colour = colours[p]; });
    case Figure::Outline: break;
    }
    OutlineDrawer drawer(outline);
    for (int32_t row = first_row; row < last_row; ++row) {
        ViewPixel* const to = view_row(s, y + row) + x;
        const uint8_t* at = data;
        int32_t column = 0;
        const auto step = [&](auto&& visible, auto&& run) {
            if (*at == invisible) { run(int32_t(at[1])); column += at[1]; at += 2; }
            else { visible(); ++column; ++at; }
        };
        while (column < first) step([] {}, [](int32_t) {});
        if (column < last) {
            drawer.begin_row();
            while (column < last) step([&] { drawer.visible(to[column]); }, [&](int32_t count) { drawer.invisible(count); });
            drawer.end_row();
        }
        while (column < width) step([] {}, [](int32_t) {});
        data = at;
    }
}

// ---- the ground of a city, and the end ---------------------------------------------------------------------------
void Picture::draw_ground(Surface& s, ChangedArea& changed, int32_t from_x, int32_t from_y, int32_t x, int32_t y, uint8_t light) {
    const int32_t right = std::min(width() - from_x, changed.width()), bottom = std::min(height() - from_y, changed.height());
    const uint16_t* const colours = palette()->colours;
    for (int32_t line = 0; line < bottom; ++line) {
        const uint8_t* const from = data().get() + (from_y + line) * width() + from_x; // not limited on the left and above
        ViewPixel* const to = view_row(s, y + line) + x;
        for (const ChangedArea::Span* span = changed.line(line); uint16_t(span->left) != uint16_t(ChangedArea::Span::kNone) && span->left < right; ++span)
            if (const int32_t count = std::min(int32_t(span->right), right) - span->left; seen_columns == 1) put_view_pixels(to + span->left, from + span->left, count, colours, light);
            else put_seen_view_pixels(to + span->left, from + span->left, count, colours, light, x + span->left, seen_columns);
    }
}
void Sprite::compose(Surface& s, ChangedArea& changed, const uint8_t* view, int32_t x, int32_t y, int32_t zoom) {
    if (zoom < 0 || zoom > 2) return;
    const int32_t round_up = (1 << zoom) - 1;
    const int32_t lines = std::min(changed.height(), int32_t(rows())) >> zoom;
    for (int32_t line = 0; line < lines; ++line) {
        const auto* const from_row = reinterpret_cast<const ViewPixel*>(view + (line << zoom) * row_bytes());
        uint16_t* const to_row = s.pixels().get() + (y + line) * s.row() + x;
        const auto& pattern = kLightPattern[(lines - line) & 3];
        for (const ChangedArea::Span* span = changed.line(line << zoom); uint16_t(span->left) != uint16_t(ChangedArea::Span::kNone); ++span) {
            const int32_t first = (span->left + round_up) >> zoom, count = (span->right - span->left) >> zoom;
            darken_view_row(from_row + (first << zoom), 1 << zoom, count, pattern, to_row + first);
        }
    }
}
} // namespace pc2::sim
