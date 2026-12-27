#pragma once
// A small software canvas for the tests of the replay, and what the game draws.
#include <gtest/gtest.h>
#include <algorithm>
#include <cstring>
#include <map>
#include "formats/blocks.h"
#include "mirror/internal.h"

namespace pc2::mirror {
// Layers at their real scale, point sampling, no filtering.
class SoftCanvas : public Canvas {
public:
    struct Plane { int w = 0, h = 0, scale = 1; PixelFormat format = PixelFormat::RGBA8; std::vector<uint32_t> px; };
    std::map<uint32_t, Plane> textures, layers;
    size_t most_textures = ~size_t(0);
    int refused = 0, created = 0, drawn = 0, compressed = 0;
    bool has_blocks = false;
    TextureId create_texture(int w, int h, PixelFormat f, bool) override { if (textures.size() >= most_textures) { ++refused; return 0; } ++created; textures[++next] = {w, h, 1, f, std::vector<uint32_t>(size_t(w * h))}; return next; }
    TextureId create_compressed_texture(int w, int h, BlockFormat f, std::span<const std::byte> levels) override {
        EXPECT_TRUE(has_blocks);
        EXPECT_EQ(levels.size(), formats::blocks_size(w, h, f));
        auto copy = std::make_shared<std::byte[]>(levels.size());
        std::ranges::copy(levels, copy.get());
        ++created; ++compressed;
        textures[++next] = {w, h, 1, PixelFormat::RGBA8, formats::decode_blocks({w, h, levels.size(), std::move(copy), f}).rgba};
        return next;
    }
    bool takes_blocks(BlockFormat) const override { return has_blocks; }
    void update_texture(TextureId t, Rect r, const void* data, size_t stride) override { write(textures.at(t), r, data, stride, textures.at(t).format); }
    void destroy_texture(TextureId t) override { EXPECT_EQ(textures.erase(t), 1u); }
    LayerId create_layer(int w, int h, int scale) override { layers[++next] = {w * scale, h * scale, scale, PixelFormat::RGBA8, std::vector<uint32_t>(size_t(w * h * scale * scale), 0xff000000u)}; return next; }
    void destroy_layer(LayerId l) override { EXPECT_EQ(layers.erase(l), 1u); }
    void upload_layer(LayerId l, Rect r, const void* data, size_t stride, PixelFormat f, bool) override {
        Plane tmp{r.w, r.h, 1, f, std::vector<uint32_t>(size_t(r.w * r.h))}, &p = layers.at(l);
        write(tmp, {0, 0, r.w, r.h}, data, stride, f);
        for (int y = 0; y < r.h * p.scale; ++y) for (int x = 0; x < r.w * p.scale; ++x) p.px[size_t((r.y * p.scale + y) * p.w + r.x * p.scale + x)] = tmp.px[size_t(y / p.scale * r.w + x / p.scale)] | 0xff000000u;
    }
    void copy_layer(LayerId d, int dx, int dy, LayerId s, Rect r) override {
        Plane &to = layers.at(d); const Plane from = layers.at(s);
        for (int y = 0; y < r.h * to.scale; ++y) for (int x = 0; x < r.w * to.scale; ++x) to.px[size_t((dy * to.scale + y) * to.w + dx * to.scale + x)] = from.px.at(size_t((r.y * from.scale + y) * from.w + r.x * from.scale + x));
    }
    void draw(LayerId l, std::span<const SpriteDraw> all) override {
        Plane& p = layers.at(l);
        drawn += int(all.size());
        for (const SpriteDraw& d : all) {
            const Plane* t = d.texture ? &textures.at(d.texture) : nullptr;
            for (int y = 0; y < p.h; ++y) for (int x = 0; x < p.w; ++x) {
                const float gx = (float(x) + 0.5f) / float(p.scale), gy = (float(y) + 0.5f) / float(p.scale);
                if (gx < d.dest.x || gy < d.dest.y || gx >= d.dest.x + d.dest.w || gy >= d.dest.y + d.dest.h) continue;
                if (d.clip.w && (gx < float(d.clip.x) || gy < float(d.clip.y) || gx >= float(d.clip.x + d.clip.w) || gy >= float(d.clip.y + d.clip.h))) continue;
                uint32_t s = d.color;
                if (t) s = mul(t->px[size_t(int(d.source.y + (gy - d.dest.y) / d.dest.h * d.source.h) * t->w + int(d.source.x + (gx - d.dest.x) / d.dest.w * d.source.w))], d.color);
                uint32_t& to = p.px[size_t(y * p.w + x)];
                const uint32_t a = d.blend == Blend::Opaque ? 255 : s >> 24;
                if (d.blend == Blend::Multiply) to = mul(to, s) | 0xff000000u;
                else {
                    uint32_t out = 0xff000000u;
                    for (int c = 0; c < 24; c += 8) out |= ((s >> c & 255) * a + (to >> c & 255) * (255 - a)) / 255 << c;
                    to = out;
                }
            }
        }
    }
    void present(std::span<const PresentQuad>) override {}
    void resize() override {}
    void set_vsync(bool) override {}
    std::vector<uint32_t> read_window(int&, int&) override { return {}; }
    std::vector<uint32_t> read_layer(LayerId l, int& w, int& h) override { w = layers.at(l).w; h = layers.at(l).h; return layers.at(l).px; }
    RendererStats stats() const override { return {}; }
    bool lost() const override { return false; }
private:
    static uint32_t mul(uint32_t a, uint32_t b) { uint32_t o = 0; for (int c = 0; c < 32; c += 8) o |= (a >> c & 255) * (b >> c & 255) / 255 << c; return o; }
    static void write(Plane& p, Rect r, const void* data, size_t stride, PixelFormat f) {
        for (int y = 0; y < r.h; ++y) {
            const auto* row = static_cast<const uint8_t*>(data) + size_t(y) * stride;
            for (int x = 0; x < r.w; ++x) p.px.at(size_t((r.y + y) * p.w + r.x + x)) = f == PixelFormat::Grey8 ? row[x] * 0x010101u | 0xff000000u : f == PixelFormat::RGB565 ? rgba_565(reinterpret_cast<const uint16_t*>(row)[x]) : reinterpret_cast<const uint32_t*>(row)[x];
        }
    }
    uint32_t next = 0;
};

inline ImagePtr picture(int w, int h, uint16_t color, std::initializer_list<int> holes = {}) {
    auto m = std::make_shared<Image>();
    m->w = w; m->h = h; m->bpp = 16; m->key = 1;
    std::vector<uint16_t> px(size_t(w * h), color);
    for (int i : holes) px[size_t(i)] = 1;
    if (holes.size()) m->flags = formats::kKeyed;
    m->bytes.resize(px.size() * 2);
    std::memcpy(m->bytes.data(), px.data(), m->bytes.size());
    return m;
}
inline Cmd draw(uint32_t target, ImagePtr m, int x, int y) {
    Cmd c;
    c.op = Cmd::Draw; c.target = target; c.x = x; c.y = y; c.clip = {x, y, x + m->w, y + m->h}; c.image = std::move(m);
    return c;
}
inline Cmd fill(uint32_t target, Box b, uint16_t color) { Cmd c; c.op = Cmd::Fill; c.target = target; c.clip = b; c.color = color; return c; }
inline Cmd base(uint32_t target, int w, int h, uint16_t color) { Cmd c; c.op = Cmd::Base; c.target = target; c.w = w; c.h = h; c.color = color; return c; }
inline Cmd canvas(uint32_t target, uint32_t source, int x, int y, int w, int h, int key) { Cmd c; c.op = Cmd::Surface; c.target = target; c.source = source; c.x = x; c.y = y; c.clip = {x, y, x + w, y + h}; c.key = key; return c; }
} // namespace pc2::mirror
