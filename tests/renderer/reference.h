#pragma once
// Straightforward CPU model of the documented Canvas behaviour, written from canvas.h rather than from the shaders.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <span>
#include <vector>
#include "renderer/canvas.h"

namespace pc2::test {
using Color = std::array<double, 4>; // 0..1, premultiplied

struct Picture {
    int w = 0, h = 0;
    std::vector<uint32_t> px; // RGBA8
    Picture() = default;
    Picture(int w_, int h_, uint32_t fill = 0) : w(w_), h(h_), px(size_t(w_) * size_t(h_), fill) {}
    uint32_t& at(int x, int y) { return px[size_t(y) * size_t(w) + size_t(x)]; }
    uint32_t at(int x, int y) const { return px[size_t(y) * size_t(w) + size_t(x)]; }
};

inline int quantize(double v) { return int(std::floor(std::clamp(v, 0.0, 1.0) * 255 + 0.5)); }
inline Color unpack(uint32_t v) { return {(v & 255) / 255.0, (v >> 8 & 255) / 255.0, (v >> 16 & 255) / 255.0, (v >> 24) / 255.0}; }
inline uint32_t pack(const Color& c) {
    return uint32_t(quantize(c[0])) | uint32_t(quantize(c[1])) << 8 | uint32_t(quantize(c[2])) << 16 | uint32_t(quantize(c[3])) << 24;
}

inline Color straight_pixel(PixelFormat f, const uint8_t* p) {
    if (f == PixelFormat::RGB565 || f == PixelFormat::XRGB1555) {
        const int v = p[0] | p[1] << 8;
        if (f == PixelFormat::RGB565) return {(v >> 11) / 31.0, (v >> 5 & 63) / 63.0, (v & 31) / 31.0, 1};
        return {(v >> 10 & 31) / 31.0, (v >> 5 & 31) / 31.0, (v & 31) / 31.0, 1};
    }
    if (f == PixelFormat::Grey8) return {p[0] / 255.0, p[0] / 255.0, p[0] / 255.0, 1};
    const int r = f == PixelFormat::RGBA8 ? 0 : 2;
    return {p[r] / 255.0, p[1] / 255.0, p[2 - r] / 255.0, p[3] / 255.0};
}
inline int pixel_size(PixelFormat f) { return f == PixelFormat::Grey8 ? 1 : f == PixelFormat::RGB565 || f == PixelFormat::XRGB1555 ? 2 : 4; }

struct Texture {
    std::vector<Picture> levels; // premultiplied
    PixelFormat format;
    Texture(int w, int h, PixelFormat f, bool mipmaps) : format(f) {
        levels.emplace_back(w, h);
        while (mipmaps && (w > 1 || h > 1)) levels.emplace_back(w = std::max(w / 2, 1), h = std::max(h / 2, 1));
    }
    void update(Rect r, const void* pixels, size_t stride) {
        for (int y = 0; y < r.h; ++y)
            for (int x = 0; x < r.w; ++x) {
                Color c = straight_pixel(format, static_cast<const uint8_t*>(pixels) + size_t(y) * stride + size_t(x * pixel_size(format)));
                for (int i = 0; i < 3; ++i) c[size_t(i)] *= c[3];
                levels[0].at(r.x + x, r.y + y) = pack(c);
            }
        for (size_t l = 1; l < levels.size(); ++l) // even sizes only
            for (int y = 0; y < levels[l].h; ++y)
                for (int x = 0; x < levels[l].w; ++x) {
                    const Picture& p = levels[l - 1];
                    Color sum{};
                    for (int j = 0; j < 4; ++j) {
                        const Color c = unpack(p.at(std::min(2 * x + (j & 1), p.w - 1), std::min(2 * y + (j >> 1), p.h - 1)));
                        for (size_t i = 0; i < 4; ++i) sum[i] += c[i] / 4;
                    }
                    levels[l].at(x, y) = pack(sum);
                }
    }
};

struct Mapping { double x, y, dx, dy; int x0, y0, x1, y1; }; // texel = x + pixel * dx; readable texels [x0, x1)

inline Color texel(const Picture& p, const Mapping& m, int x, int y) {
    return unpack(p.at(std::clamp(x, m.x0, m.x1 - 1), std::clamp(y, m.y0, m.y1 - 1)));
}
inline Color nearest(const Picture& p, const Mapping& m, double u, double v) {
    return texel(p, m, int(std::floor(u + 1 / 256.0)), int(std::floor(v + 1 / 256.0)));
}
inline Color area(const Picture& p, const Mapping& m, double u, double v) {
    const double rx = std::abs(m.dx) / 2, ry = std::abs(m.dy) / 2;
    Color sum{};
    for (int y = int(std::floor(v - ry)); y < v + ry; ++y)
        for (int x = int(std::floor(u - rx)); x < u + rx; ++x) {
            const double w = (std::min(u + rx, x + 1.0) - std::max(u - rx, double(x))) * (std::min(v + ry, y + 1.0) - std::max(v - ry, double(y)));
            const Color c = texel(p, m, x, y);
            for (size_t i = 0; i < 4; ++i) sum[i] += w * c[i] / (4 * rx * ry);
        }
    return sum;
}
inline Color bilinear(const Picture& p, double u, double v) {
    u -= 0.5; v -= 0.5;
    const int x = int(std::floor(u)), y = int(std::floor(v));
    const double fx = u - x, fy = v - y;
    const Mapping whole{0, 0, 1, 1, 0, 0, p.w, p.h};
    Color sum{};
    for (int j = 0; j < 4; ++j) {
        const Color c = texel(p, whole, x + (j & 1), y + (j >> 1));
        const double w = (j & 1 ? fx : 1 - fx) * (j >> 1 ? fy : 1 - fy);
        for (size_t i = 0; i < 4; ++i) sum[i] += w * c[i];
    }
    return sum;
}
inline Color trilinear(const Texture& t, const Mapping& m, double u, double v) {
    const Picture& p = t.levels[0];
    const double lod = std::clamp(std::log2(std::max(std::abs(m.dx), std::abs(m.dy))), 0.0, double(t.levels.size() - 1));
    const double inset = 0.5 * std::exp2(std::ceil(lod));
    const auto limit = [inset](double at, int lo, int hi, int size) {
        const double middle = (lo + hi) / 2.0;
        const double low = lo <= 0 ? 0.0 : lo + inset, high = hi >= size ? double(size) : hi - inset;
        return std::clamp(at, std::min(low, middle), std::max(high, middle));
    };
    u = limit(u, m.x0, m.x1, p.w) / p.w;
    v = limit(v, m.y0, m.y1, p.h) / p.h;
    const size_t base = size_t(lod), next = std::min(base + 1, t.levels.size() - 1);
    const Color a = bilinear(t.levels[base], u * t.levels[base].w, v * t.levels[base].h);
    const Color b = bilinear(t.levels[next], u * t.levels[next].w, v * t.levels[next].h);
    Color out;
    for (size_t i = 0; i < 4; ++i) out[i] = a[i] + (b[i] - a[i]) * (lod - double(base));
    return out;
}

// Runs shade(u, v) -> premultiplied colour over every target pixel whose centre lies in dest.
template <class F> void fill(Picture& target, RectF source, RectF dest, Rect clip, int limit_w, int limit_h, Blend blend, uint32_t tint_rgba, F shade) {
    const double dx = double(source.w) / dest.w, dy = double(source.h) / dest.h;
    Mapping m{source.x - dest.x * dx, source.y - dest.y * dy, dx, dy, 0, 0, 0, 0};
    m.x0 = std::max(0, int(std::floor(std::min(source.x, source.x + source.w))));
    m.y0 = std::max(0, int(std::floor(std::min(source.y, source.y + source.h))));
    m.x1 = std::min(limit_w, int(std::ceil(std::max(source.x, source.x + source.w))));
    m.y1 = std::min(limit_h, int(std::ceil(std::max(source.y, source.y + source.h))));
    const Color tint = unpack(tint_rgba);
    for (int y = 0; y < target.h; ++y)
        for (int x = 0; x < target.w; ++x) {
            const double cx = x + 0.5, cy = y + 0.5;
            if (cx < dest.x || cy < dest.y || cx >= double(dest.x) + dest.w || cy >= double(dest.y) + dest.h) continue;
            if (clip.w && (x < clip.x || y < clip.y || x >= clip.x + clip.w || y >= clip.y + clip.h)) continue;
            Color s = shade(m, m.x + cx * dx, m.y + cy * dy);
            const Color d = unpack(target.at(x, y));
            Color out{0, 0, 0, 1};
            const double a = s[3] * tint[3];
            for (size_t i = 0; i < 3; ++i) {
                const double c = s[i] * tint[i];
                switch (blend) {
                case Blend::Opaque: out[i] = c; break;
                case Blend::Alpha: out[i] = c * tint[3] + d[i] * (1 - a); break;
                case Blend::Additive: out[i] = c * tint[3] + d[i]; break;
                case Blend::Multiply: out[i] = d[i] * (c * tint[3] + 1 - a); break;
                }
            }
            target.at(x, y) = pack(out);
        }
}

struct Layer {
    Picture picture;
    int scale;
    Layer(int w, int h, int s) : picture(w * s, h * s, 0xff000000u), scale(s) {}

    void upload(Rect r, const void* pixels, size_t stride, PixelFormat f, bool smooth) {
        const auto pixel = [&](int x, int y) {
            Color c = straight_pixel(f, static_cast<const uint8_t*>(pixels) + size_t(std::clamp(y, 0, r.h - 1)) * stride +
                                            size_t(std::clamp(x, 0, r.w - 1) * pixel_size(f)));
            c[3] = 1;
            return c;
        };
        const auto cubic = [](double t) { return std::array{(-t * t * t + 2 * t * t - t) / 2, (3 * t * t * t - 5 * t * t + 2) / 2,
                                                            (-3 * t * t * t + 4 * t * t + t) / 2, (t * t * t - t * t) / 2}; };
        for (int y = 0; y < r.h * scale; ++y)
            for (int x = 0; x < r.w * scale; ++x) {
                const int tx = r.x * scale + x, ty = r.y * scale + y;
                if (tx < 0 || ty < 0 || tx >= picture.w || ty >= picture.h) continue;
                if (!smooth) { picture.at(tx, ty) = pack(pixel(x / scale, y / scale)); continue; }
                const double u = (x + 0.5) / scale - 0.5, v = (y + 0.5) / scale - 0.5;
                const int bx = int(std::floor(u)), by = int(std::floor(v));
                const auto wx = cubic(u - bx), wy = cubic(v - by);
                Color sum{}, lo{1, 1, 1, 1}, hi{};
                for (int j = 0; j < 4; ++j)
                    for (int i = 0; i < 4; ++i) {
                        const Color c = pixel(bx + i - 1, by + j - 1);
                        for (size_t k = 0; k < 4; ++k) {
                            sum[k] += wx[size_t(i)] * wy[size_t(j)] * c[k];
                            if (i % 3 && j % 3) { lo[k] = std::min(lo[k], c[k]); hi[k] = std::max(hi[k], c[k]); }
                        }
                    }
                for (size_t k = 0; k < 4; ++k) sum[k] = std::clamp(sum[k], lo[k], hi[k]);
                picture.at(tx, ty) = pack(sum);
            }
    }

    void copy(int dx, int dy, const Layer& src, Rect r) {
        const Picture before = src.picture; // overlapping self copies behave as if the source were read first
        const int x0 = std::max(r.x, 0), y0 = std::max(r.y, 0);
        const int x1 = std::min(r.x + r.w, before.w / src.scale), y1 = std::min(r.y + r.h, before.h / src.scale);
        if (x1 <= x0 || y1 <= y0) return;
        const float s = float(src.scale), d = float(scale);
        const RectF from{float(x0) * s, float(y0) * s, float(x1 - x0) * s, float(y1 - y0) * s};
        const RectF to{float(dx + x0 - r.x) * d, float(dy + y0 - r.y) * d, float(x1 - x0) * d, float(y1 - y0) * d};
        fill(picture, from, to, {}, before.w, before.h, Blend::Opaque, 0xffffffff, [&](const Mapping& m, double u, double v) {
            return src.scale > scale ? area(before, m, u, v) : nearest(before, m, u, v); });
    }

    void draw(const SpriteDraw& s, const Texture* t) {
        const float k = float(scale);
        const RectF dest{s.dest.x * k, s.dest.y * k, s.dest.w * k, s.dest.h * k};
        const Rect clip{s.clip.x * scale, s.clip.y * scale, s.clip.w * scale, s.clip.h * scale};
        fill(picture, s.source, dest, clip, t ? t->levels[0].w : 0, t ? t->levels[0].h : 0, s.blend, s.color, [&](const Mapping& m, double u, double v) {
            return !t ? Color{1, 1, 1, 1} : s.linear ? trilinear(*t, m, u, v) : nearest(t->levels[0], m, u, v); });
    }
};

inline void present(Picture& window, const PresentQuad& q, const Picture& image, int scale) {
    const float k = float(scale);
    const RectF source{q.source.x * k, q.source.y * k, q.source.w * k, q.source.h * k};
    fill(window, source, present_rect(q), {}, image.w, image.h, q.blend, 0xffffffff, [&](const Mapping& m, double u, double v) {
        return q.filter == Filter::Nearest ? nearest(image, m, u, v) : area(image, m, u, v); });
}
} // namespace pc2::test
