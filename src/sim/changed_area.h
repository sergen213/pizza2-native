#pragma once
#include "sim/object.h"

namespace pc2::sim {
struct Rect { int32_t left, top, right, bottom; };

// The parts of a picture that have to be drawn again: a few spans for every line.
struct ChangedArea : Object {
    static constexpr uint32_t kBytes = 0x18;
    struct Span {
        int16_t left, right;                    // left = kNone: unused, and so are all that follow
        static constexpr int16_t kNone = -1;
    };
    int32_t& width() { return field<int32_t>(0x04); }
    int32_t& height() { return field<int32_t>(0x08); }
    int32_t& spans_per_line() { return field<int32_t>(0x0c); }
    int32_t& line_size() { return field<int32_t>(0x10); }       // in 16-bit units; there is one more span, always unused, as an end mark
    Ptr<Span>& spans() { return field<Ptr<Span>>(0x14); }
    Span* line(int32_t y) { return spans().get() + y * (line_size() / 2); }

    void create(int32_t width, int32_t height, int32_t spans_per_line); // all fields but the vtable
    void clear();
    void add(const Rect&);                      // the part outside of the picture is ignored
private:
    void add(Span* line, int32_t left, int32_t right);
    int32_t close_smallest_gap(Span* line);     // returns the span that got larger
};
} // namespace pc2::sim
