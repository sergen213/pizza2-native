#pragma once
// Reading one row of data that is stored in runs, see Image.
#include <algorithm>
#include <cstdint>

namespace pc2::sim {
template <class Unit, bool kCovers> class RowReader {
public:
    static constexpr int kStep = kCovers ? 2 : 1;               // units of a visible pixel
    RowReader(const Unit* at, Unit key) : at_(at), key_(key) {}

    int32_t x() const { return x_; }
    const Unit* at() const { return at_; }
    void skip_to(int32_t to) {                                  // may end behind it, after a run
        while (x_ < to) {
            if (*at_ == key_) { x_ += at_[1]; at_ += 2; }
            else { ++x_; at_ += kStep; }
        }
    }
    // Calls visible(x, unit) for the visible pixels up to a column.
    template <class Visible> void read_to(int32_t to, Visible&& visible) {
        const Unit* at = at_;
        int32_t x = x_;
        while (x < to) {
            if (*at == key_) { x += at[1]; at += 2; }
            else { visible(x, at); ++x; at += kStep; }
        }
        at_ = at;
        x_ = x;
    }
    const Unit* end(int32_t width) { skip_to(width); return at_; } // the next row
private:
    const Unit* at_;
    int32_t x_ = 0;
    Unit key_;
};
} // namespace pc2::sim
