// Lines and circles.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <utility>
#include "sim/surface.h"

namespace pc2::sim {
namespace {
constexpr int32_t kViewPixelBytes = 3;
// Here green keeps its sixth bit.
uint16_t line_colour(uint32_t c) { return uint16_t((c & 0xf8) << 8 | (c >> 5 & 0x7e0) | (c >> 19 & 0x1f)); }
void put(Surface& s, int32_t x, int32_t y, uint16_t colour) {
    std::memcpy(reinterpret_cast<std::byte*>(s.pixels().get()) + y * s.row() + x * kViewPixelBytes, &colour, sizeof colour);
}
bool shows(Surface& s, int32_t x, int32_t y) { return x >= s.clip_left() && x < s.clip_right() && y >= s.clip_top() && y < s.clip_bottom(); }
int32_t sign(int32_t v) { return (v > 0) - (v < 0); }
} // namespace

void Surface::plot_in_view(int32_t x, int32_t y, uint16_t colour) {
    if (x >= 0 && x < width() && y >= 0 && y < height()) put(*this, x, y, colour);
}
void Surface::draw_line_in_view(int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint32_t first_half, uint32_t second_half) {
    uint16_t first = line_colour(first_half), second = line_colour(second_half);
    if (x1 == x2 || y1 == y2) {                     // along the edges, from the left or from above
        const bool down = x1 == x2;
        if (down ? y2 < y1 : x2 < x1) { std::swap(x1, x2); std::swap(y1, y2); std::swap(first, second); }
        const int32_t across = down ? x1 : y1;
        if (across < (down ? clip_left() : clip_top()) || across >= (down ? clip_right() : clip_bottom())) return;
        const int32_t begin = std::max(down ? y1 : x1, down ? clip_top() : clip_left()),
            end = std::min(down ? y2 : x2, (down ? clip_bottom() : clip_right()) - 1);
        const int32_t middle = ((end - begin) >> 1) + begin; // of what is visible
        for (int32_t i = begin; i <= end; ++i) {
            const uint16_t colour = i < middle || (down && i == end) ? first : second; // the last point of a line down has the wrong colour
            down ? put(*this, across, i, colour) : put(*this, i, across, colour);
        }
        return;
    }
    const int32_t dx = std::abs(x2 - x1), dy = std::abs(y2 - y1), length = std::max(dx, dy), other = std::min(dx, dy);
    const int32_t step_x = sign(x2 - x1), step_y = sign(y2 - y1);
    const bool flat = dy <= dx;
    int32_t x = x1, y = y1, error = -length;
    if (shows(*this, x, y)) put(*this, x, y, first);
    for (int32_t left = length; left > 0; --left) {
        error += 2 * other;
        const bool both = error >= 0;
        if (both) error -= 2 * length;
        if (flat || both) x += step_x;
        if (!flat || both) y += step_y;
        if (shows(*this, x, y)) put(*this, x, y, left > length / 2 ? first : second);
    }
}

namespace {
// One half of a circle, from its middle line up or down.
class HalfDisc {
public:
    HalfDisc(Surface& s, int32_t x, uint16_t colour) : s_(s), x_(x), colour_(colour) {}
    void row(int32_t y, int32_t half_width) {
        const int32_t left = x_ - half_width, right = x_ + half_width;
        if (is_visible(y)) {
            line_ = s_.pixels().get() + y * s_.row();
            // The edge has no gaps where it is flat.
            for (int32_t c = has_row_ && left_ != left ? left_ + 1 : left; c <= left; ++c) plot(c);
            for (int32_t c = has_row_ && right_ != right ? right_ - 1 : right; c >= right; --c) plot(c);
            if (y & 1) {                            // every fourth pixel of every second row, moved by two each time
                int32_t c = (left & ~3) | (y & 2 ? 0 : 2);
                if (c < left) c += 4;
                for (; c < right; c += 4) plot(c);
            }
        }
        left_ = left;
        right_ = right;
        has_row_ = true;
    }
    void close(int32_t y) {
        if (!has_row_ || !is_visible(y)) return;
        line_ = s_.pixels().get() + y * s_.row();
        for (int32_t c = left_ + 1; c <= right_; ++c) plot(c);
    }
private:
    bool is_visible(int32_t y) { return y >= s_.clip_top() && y < s_.clip_bottom(); }
    void plot(int32_t c) { if (c >= s_.clip_left() && c < s_.clip_right()) line_[c] = colour_; }
    Surface& s_;
    const int32_t x_;
    const uint16_t colour_;
    uint16_t* line_ = nullptr;
    int32_t left_ = 0, right_ = 0;                  // of the row before
    bool has_row_ = false;
};
} // namespace
void Surface::draw_disc(int32_t x, int32_t y, int32_t radius, uint16_t colour) {
    HalfDisc below(*this, x, colour), above(*this, x, colour);
    for (int32_t i = 0; i < radius; ++i) {
        if (y + i > clip_bottom() && y - i < clip_top()) return;
        const auto half_width = int32_t(std::sqrt(double(radius * radius - i * i)) + 0.5);
        below.row(y + i, half_width);
        above.row(y - i, half_width);
    }
    if (radius < 1) return;
    below.close(y + radius);
    above.close(y - radius);
}
} // namespace pc2::sim
