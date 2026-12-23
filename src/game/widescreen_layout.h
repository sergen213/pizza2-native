#pragma once
// Arithmetic of the wide view, free of guest memory so that it can be tested alone (docs/widescreen-analysis.md).
#include <algorithm>
#include <cstdint>
#include <span>
#include <vector>

namespace pc2::game::layout {
constexpr int kSidebar = 204;        // 596 of the original 800 columns show the map
constexpr int kCityWidth = 4062;     // columns the camera can reach in the smallest city (Paris; 4094 in the others)
constexpr int kMaxWidth = (kCityWidth / 2 + kSidebar) & ~1; // still allows the first zoom level

// Width with the shape of the window at 600 lines.
constexpr int logical_width(int window_w, int window_h) {
    if (window_w <= 0 || window_h <= 0) return 800;
    return int(std::clamp<int64_t>(int64_t(window_w) * 600 / window_h, 800, kMaxWidth)) & ~1;
}
// Each zoom level doubles the part of the city shown.
constexpr int max_zoom(int width) { return (width - kSidebar) << 2 <= kCityWidth ? 2 : 1; }

constexpr int floor_div(int a, int b) { return a / b - (a % b < 0); } // b > 0

struct Cell { int column, row; };
struct Lattice {
    int x, y, width, height;         // position of cell (0, 0), size of a cell
    constexpr Cell at(int px, int py) const {
        const int difference = floor_div(px - x, width / 2), sum = floor_div(py - y, height / 2);
        const int column = floor_div(sum + difference, 2);
        return {column, sum - column};
    }
};

struct Range { int low, high; };
// Camera range for a room: the original one while the picture fills the view, else the picture in the middle.
constexpr Range room_camera(int low, int high, int art_left, int art_right, int view) {
    if (low <= high) return {low, high};
    const int centre = floor_div(art_left + art_right - view, 2);
    return {centre, centre};
}

struct Picture {
    int width, height;
    std::vector<uint16_t> pixels;    // RGB565
    uint16_t at(int x, int y) const { return pixels[size_t(y) * size_t(width) + size_t(x)]; }
};
// Expands the game's run-length coding (key byte + count = that many key bytes). Empty when the data does not match.
std::vector<uint8_t> unpack_runs(std::span<const uint8_t> data, uint8_t key, size_t size);

// Mean colour of a few columns from `first` on, one per row and smoothed between the rows.
constexpr int kEdgeColumns = 16;
std::vector<uint16_t> edge_colours(const Picture& art, int first);

// Columns [left, right) of the destination show the picture moved right by shift.
struct Piece { int left, right, shift; };
// Makes a horizontal bar `extra` columns wider by repeating columns between first and last where the seams show least.
std::vector<Piece> stretch(const Picture& art, int first, int last, int extra);
} // namespace pc2::game::layout
