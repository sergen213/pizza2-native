#pragma once
// Where the game's picture lies in the window, in physical pixels. One mapping for drawing, mouse, controller and warps.
#include <algorithm>
#include <cmath>

namespace pc2::app {
struct Layout {
    double scale = 1, x = 0, y = 0;
    int view_x = 0, view_w = 800, view_h = 600;
    // Main menu in a wide window: everything from column `split` on stands at the right edge of the window, the rest of
    // the picture stays centred. 0 = the picture is in one piece.
    int split = 0;
    double column_x = 0;

    static Layout fit(int win_w, int win_h, int view_x, int view_w, int view_h, bool whole_scale) {
        Layout l;
        l.view_x = view_x; l.view_w = view_w; l.view_h = view_h;
        l.scale = std::min(double(win_w) / view_w, double(win_h) / view_h);
        if (whole_scale && l.scale >= 1) l.scale = std::floor(l.scale);
        l.x = std::round((win_w - view_w * l.scale) / 2);
        l.y = std::round((win_h - view_h * l.scale) / 2);
        return l;
    }
    void split_at(int column, int win_w) {
        split = column;
        column_x = std::round(win_w - (view_x + view_w - column) * scale);
    }
    // The gap between the two parts belongs to no control: it reports the last column before the split.
    double guest_x(double px) const {
        if (!split) return (px - x) / scale + view_x;
        if (px >= column_x) return (px - column_x) / scale + split;
        return std::min((px - x) / scale + view_x, split - 1.0);
    }
    double guest_y(double py) const { return (py - y) / scale; }
    double window_x(double gx) const { return split && gx >= split ? column_x + (gx - split) * scale : x + (gx - view_x) * scale; }
    double window_y(double gy) const { return y + gy * scale; }
};
} // namespace pc2::app
