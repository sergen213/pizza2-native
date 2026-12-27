// The parts of the map's picture that have to be drawn again, line by line.
#include "sim/changed_area.h"
#include <algorithm>
#include <cstring>
#include "sim/host.h"

namespace pc2::sim {
void ChangedArea::create(int32_t new_width, int32_t new_height, int32_t new_spans_per_line) {
    width() = new_width;
    height() = new_height;
    spans_per_line() = new_spans_per_line;
    line_size() = 2 * (new_spans_per_line + 1);
    spans() = static_cast<Span*>(host().allocate(uint32_t(line_size() * height()) * sizeof(int16_t)));
    clear();
}
void ChangedArea::clear() { std::memset(spans().get(), 0xff, size_t(line_size()) * size_t(height()) * sizeof(int16_t)); }

void ChangedArea::add(const Rect& r) {
    const int32_t left = std::min(std::max(r.left, 0), width()), right = std::min(r.right, width());
    const int32_t top = std::min(std::max(r.top, 0), height()), bottom = std::min(r.bottom, height());
    if (right <= left) return;
    for (int32_t y = top; y < bottom; ++y) add(spans().get() + y * (line_size() / 2), left, right);
}
int32_t ChangedArea::close_smallest_gap(Span* line) {
    int32_t smallest = 0;
    for (int32_t i = 1; i < spans_per_line() - 1; ++i)
        if (line[i + 1].left - line[i].right < line[smallest + 1].left - line[smallest].right) smallest = i;
    line[smallest].right = line[smallest + 1].right;
    std::copy(line + smallest + 2, line + spans_per_line() + 1, line + smallest + 1);
    return smallest;
}
void ChangedArea::add(Span* const line, int32_t left, int32_t right) {
    Span* const end = line + spans_per_line(); // the end mark
    const Span added{int16_t(left), int16_t(right)};
    Span* s = std::find_if(line, end, [&](const Span& i) { return i.left == Span::kNone || i.right >= left; });
    if (s == end) {                             // behind all others, and no room
        if (end[-1].left != Span::kNone) close_smallest_gap(line);
        end[-1] = added;
        return;
    }
    if (s->left == Span::kNone) { *s = added; return; }
    if (right < s->left) {
        // When the gap that closes is the one where the new span belongs, the spans are no longer in order.
        if (end[-1].left != Span::kNone && close_smallest_gap(line) < s - line) --s;
        std::copy_backward(s, end, end + 1);
        *s = added;
        return;
    }
    s->left = std::min(s->left, added.left);
    if (s->right >= right) return;
    s->right = added.right;
    while (s[1].left != Span::kNone && s[1].left <= right) {
        s->right = std::max(s->right, s[1].right);
        std::copy(s + 2, end + 1, s + 1);
    }
}
} // namespace pc2::sim
