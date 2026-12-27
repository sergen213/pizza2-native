#include "game/widescreen_layout.h"
#include <array>
#include <cstdlib>
#include <limits>

namespace pc2::game::layout {
namespace {
using Colour = std::array<float, 3>; // in units of the 5-bit channels
Colour colour(uint16_t p) { return {float(p >> 11), float(p >> 5 & 63) / 2, float(p & 31)}; }
float difference(const Colour& p, const Colour& q) { return std::abs(p[0] - q[0]) + std::abs(p[1] - q[1]) + std::abs(p[2] - q[2]); }
// Mean over 8 columns and 5 rows. The art is dithered: a step in brightness shows more than different single pixels.
std::vector<Colour> smoothed(const Picture& art) {
    std::vector<Colour> out(art.pixels.size());
    for (int y = 0; y < art.height; ++y)
        for (int x = 0; x < art.width; ++x) {
            Colour& sum = out[size_t(y) * size_t(art.width) + size_t(x)];
            for (int v = y - 2; v <= y + 2; ++v)
                for (int u = x - 4; u < x + 4; ++u) {
                    const Colour c = colour(art.at(std::clamp(u, 0, art.width - 1), std::clamp(v, 0, art.height - 1)));
                    for (size_t k = 0; k < 3; ++k) sum[k] += c[k] / 40;
                }
        }
    return out;
}
} // namespace

std::vector<uint8_t> unpack_runs(std::span<const uint8_t> data, uint8_t key, size_t size) {
    std::vector<uint8_t> out;
    out.reserve(size);
    for (size_t i = 0; i < data.size() && out.size() < size; ++i) {
        if (data[i] != key) out.push_back(data[i]);
        else if (++i < data.size()) out.insert(out.end(), std::min<size_t>(data[i], size - out.size()), key);
    }
    return out.size() == size ? out : std::vector<uint8_t>{};
}

std::vector<uint16_t> edge_colours(const Picture& art, int first) {
    constexpr int kRadius = 28; // two passes of a box are close to a Gaussian
    if (art.pixels.empty() || art.width < kEdgeColumns) return {};
    std::vector<std::array<float, 3>> rows(size_t(art.height)), smooth(rows.size());
    for (int y = 0; y < art.height; ++y)
        for (int x = first; x < first + kEdgeColumns; ++x) {
            const uint16_t p = art.at(x, y);
            rows[size_t(y)][0] += float(p >> 11); rows[size_t(y)][1] += float(p >> 5 & 63); rows[size_t(y)][2] += float(p & 31);
        }
    for (int pass = 0; pass < 2; ++pass) {
        for (int y = 0; y < art.height; ++y) {
            smooth[size_t(y)] = {};
            for (int i = -kRadius / 2; i <= kRadius / 2; ++i)
                for (size_t k = 0; k < 3; ++k) smooth[size_t(y)][k] += rows[size_t(std::clamp(y + i, 0, art.height - 1))][k] / (kRadius / 2 * 2 + 1);
        }
        rows.swap(smooth);
    }
    std::vector<uint16_t> out;
    for (const auto& r : rows) out.push_back(uint16_t(int(r[0] / kEdgeColumns) << 11 | int(r[1] / kEdgeColumns) << 5 | int(r[2] / kEdgeColumns)));
    return out;
}

std::vector<Piece> stretch(const Picture& art, int first, int last, int extra) {
    if (extra <= 0) return {{0, art.width, 0}};
    // The picture is continued by jumping back from column `from` to an earlier column `to` that looks alike. All jumps
    // start right of the middle and land left of it, so any sequence of them is possible.
    struct Jump { int from, to; float cost; };
    const int middle = (first + last) / 2, longest = last - first;
    const std::vector<Colour> smooth = smoothed(art);
    std::vector<Jump> jumps(size_t(longest) + 1);
    for (int length = 1; length <= longest; ++length) {
        Jump best{middle, middle - length, std::numeric_limits<float>::max()};
        for (int from = std::max(middle, first + length); from <= std::min(last, middle + length); ++from) {
            float coarse = 0, fine = 0;
            for (int y = 0; y < art.height; ++y) {
                const size_t row = size_t(y) * size_t(art.width);
                coarse += difference(smooth[row + size_t(from)], smooth[row + size_t(from - length)]);
                for (int x = -1; x <= 1; ++x) fine += difference(colour(art.at(from + x, y)), colour(art.at(from - length + x, y)));
            }
            const float cost = (coarse * 3 + fine / 6) / float(art.height);
            if (cost < best.cost) best = {from, from - length, cost};
        }
        jumps[size_t(length)] = best;
    }
    // Cheapest set of jumps that adds up to the missing width; few long ones repeat less visibly than many short ones.
    constexpr float kPerJump = 1;
    std::vector<float> total(size_t(extra) + 1, std::numeric_limits<float>::max());
    std::vector<int> choice(size_t(extra) + 1);
    total[0] = 0;
    for (int sum = 1; sum <= extra; ++sum)
        for (int length = 1; length <= std::min(sum, longest); ++length)
            if (const float cost = total[size_t(sum - length)] + jumps[size_t(length)].cost + kPerJump; cost < total[size_t(sum)]) {
                total[size_t(sum)] = cost;
                choice[size_t(sum)] = length;
            }

    std::vector<Piece> pieces;
    int left = 0, shift = 0;
    for (int rest = extra; rest > 0; rest -= choice[size_t(rest)]) {
        const Jump& jump = jumps[size_t(choice[size_t(rest)])];
        pieces.push_back({left, jump.from + shift, shift});
        left = jump.from + shift;
        shift += jump.from - jump.to;
    }
    pieces.push_back({left, art.width + shift, shift});
    return pieces;
}
} // namespace pc2::game::layout
