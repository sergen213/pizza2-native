#include "renderer/canvas_core.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include "core/log.h"

namespace pc2 {
RectF present_rect(const PresentQuad& q) {
    if (q.filter != Filter::Integer || !(q.source.w > 0 && q.source.h > 0)) return q.dest;
    const float scale = std::floor(std::min(q.dest.w / q.source.w, q.dest.h / q.source.h));
    if (scale < 1) return q.dest;
    const float w = q.source.w * scale, h = q.source.h * scale;
    return {std::floor(q.dest.x + (q.dest.w - w) / 2), std::floor(q.dest.y + (q.dest.h - h) / 2), w, h};
}
} // namespace pc2

namespace pc2::render {
namespace {
constexpr size_t kFrameStreamLimit = 64u << 20;
constexpr Span kNoClip{0, 0, INT32_MAX, INT32_MAX};

inline uint32_t scale8(uint32_t c, uint32_t a) { const uint32_t t = c * a + 128; return (t + (t >> 8)) >> 8; }
inline uint32_t premultiplied(uint32_t r, uint32_t g, uint32_t b, uint32_t a) {
    return scale8(r, a) | scale8(g, a) << 8 | scale8(b, a) << 16 | a << 24;
}
// The light of a town and most grounds, every frame: nothing to multiply.
bool is_opaque(const std::byte* row, int w) {
    constexpr int kGroup = 16;
    constexpr uint32_t kAlpha = 0xff000000u;
    int x = 0;
    for (; x + kGroup <= w; x += kGroup) {
        uint32_t v[kGroup], all = kAlpha;
        std::memcpy(v, row + size_t(x) * 4, sizeof v);
        for (const uint32_t p : v) all &= p;
        if (all != kAlpha) return false;
    }
    for (; x < w; ++x) {
        uint32_t v;
        std::memcpy(&v, row + size_t(x) * 4, 4);
        if (v < kAlpha) return false;
    }
    return true;
}
inline uint32_t expand5(uint32_t v) { return (v * 527 + 23) >> 6; } // round(v * 255 / 31)
inline uint32_t expand6(uint32_t v) { return (v * 259 + 33) >> 6; } // round(v * 255 / 63)

template <class T, class F> void convert_rows(const void* src, size_t stride, int w, int h, uint32_t* dst, F f) {
    auto* row = static_cast<const std::byte*>(src);
    for (int y = 0; y < h; ++y, row += stride, dst += w)
        for (int x = 0; x < w; ++x) {
            T v;
            std::memcpy(&v, row + size_t(x) * sizeof(T), sizeof(T));
            dst[x] = f(uint32_t(v));
        }
}

// Intersects a w x h image with rect and moves the pixel pointer along.
bool clip_upload(Rect& r, int w, int h, const std::byte*& pixels, size_t stride, int bpp) {
    const int x0 = std::max(r.x, 0), y0 = std::max(r.y, 0);
    const int x1 = int(std::min<int64_t>(int64_t(r.x) + r.w, w)), y1 = int(std::min<int64_t>(int64_t(r.y) + r.h, h));
    if (!pixels || x1 <= x0 || y1 <= y0) return false;
    pixels += size_t(y0 - r.y) * stride + size_t(x0 - r.x) * size_t(bpp);
    r = {x0, y0, x1 - x0, y1 - y0};
    return true;
}

// First pixel whose centre is at or after the edge.
int first_pixel(double edge) { return int(std::ceil(std::clamp(edge, -1e6, 1e6) - 0.5)); }
} // namespace

void convert_pixels(PixelFormat format, const void* src, size_t stride, int w, int h, uint32_t* dst) {
    switch (format) {
    case PixelFormat::RGB565:
        convert_rows<uint16_t>(src, stride, w, h, dst, [](uint32_t v) {
            return expand5(v >> 11) | expand6(v >> 5 & 63) << 8 | expand5(v & 31) << 16 | 0xff000000u; });
        break;
    case PixelFormat::XRGB1555:
        convert_rows<uint16_t>(src, stride, w, h, dst, [](uint32_t v) {
            return expand5(v >> 10 & 31) | expand5(v >> 5 & 31) << 8 | expand5(v & 31) << 16 | 0xff000000u; });
        break;
    case PixelFormat::BGRA8:
        convert_rows<uint32_t>(src, stride, w, h, dst, [](uint32_t v) {
            return premultiplied(v >> 16 & 255, v >> 8 & 255, v & 255, v >> 24); });
        break;
    case PixelFormat::RGBA8:
        for (int y = 0; y < h; ++y, dst += w) {
            const auto* const row = static_cast<const std::byte*>(src) + size_t(y) * stride;
            if (is_opaque(row, w)) std::memcpy(dst, row, size_t(w) * 4);
            else convert_rows<uint32_t>(row, stride, w, 1, dst, [](uint32_t v) { return premultiplied(v & 255, v >> 8 & 255, v >> 16 & 255, v >> 24); });
        }
        break;
    case PixelFormat::Grey8: break; // copied as it is
    }
}

TextureId CanvasCore::create_texture(int w, int h, PixelFormat format, bool mipmaps) {
    if (lost_ || w <= 0 || h <= 0) return 0;
    auto image = make_image(w, h, mipmaps ? std::bit_width(unsigned(std::max(w, h))) : 1, format == PixelFormat::Grey8 ? Use::Grey : Use::Texture);
    if (!image) return 0;
    image->format = format;
    return textures_.add(std::move(image));
}

void CanvasCore::update_texture(TextureId id, Rect rect, const void* pixels, size_t stride) {
    Image* image = textures_.find(id);
    auto* bytes = static_cast<const std::byte*>(pixels);
    if (lost_ || !image || image->blocks || !clip_upload(rect, image->w, image->h, bytes, stride, bytes_per_pixel(image->format))) return;
    if (image->pass == pass_serial_) flush(); // draws recorded so far keep the old contents
    if (!image->defined && (rect.w != image->w || rect.h != image->h)) {
        limit_stream();
        clear_image(*image);
    }
    const bool had_contents = image->defined;
    const bool grey = image->format == PixelFormat::Grey8;
    const bool sent = send(*image, 0, rect, 1, size_t(rect.w) * (grey ? 1 : 4), [&](std::byte* out, int row, int rows) {
        const std::byte* const from = bytes + size_t(row) * stride;
        if (grey) for (int y = 0; y < rows; ++y) std::memcpy(out + size_t(y) * size_t(rect.w), from + size_t(y) * stride, size_t(rect.w));
        else convert_pixels(image->format, from, stride, rect.w, rows, reinterpret_cast<uint32_t*>(out)); });
    if (!sent) image->defined = had_contents; // a half-sent new picture is cleared before it is seen
    image->stale_mips = image->levels > 1;
}

// Sends an area in pieces that fit the streaming memory. fill(out, first, count) writes rows of row_bytes, each row_height texels high.
template <class F> bool CanvasCore::send(Image& image, int level, Rect area, int row_height, size_t row_bytes, F fill) {
    const int rows = (area.h + row_height - 1) / row_height, most = std::max(int(kChunkBytes / row_bytes), 1);
    for (int row = 0; row < rows; row += most) {
        limit_stream();
        const int count = std::min(most, rows - row);
        const size_t size = size_t(count) * row_bytes;
        const Stream s = stream(size);
        if (!s.data) return false;
        fill(s.data, row, count);
        const int top = row * row_height;
        copy_to_image(image, level, {area.x, area.y + top, area.w, std::min(count * row_height, area.h - top)}, s);
        image.defined = true;
        streamed_ += size;
        frame_.uploaded_bytes += size;
    }
    return true;
}

TextureId CanvasCore::create_compressed_texture(int w, int h, BlockFormat format, std::span<const std::byte> levels) {
    if (lost_ || !takes_blocks(format) || w <= 0 || h <= 0) return 0;
    const int count = std::bit_width(unsigned(std::max(w, h)));
    const auto level_size = [&](int level) { return Rect{0, 0, std::max(w >> level, 1), std::max(h >> level, 1)}; };
    const auto row_bytes = [&](Rect r) { return (size_t(r.w) + 3) / 4 * block_bytes(format); };
    const auto bytes = [&](Rect r) { return row_bytes(r) * ((size_t(r.h) + 3) / 4); };
    size_t expected = 0;
    for (int level = 0; level < count; ++level) expected += bytes(level_size(level));
    if (levels.size() != expected) {
        log::error(log::Cat::Renderer, "a compressed picture of {}x{} has {} bytes, not {}", w, h, levels.size(), expected);
        return 0;
    }
    auto image = make_image(w, h, count, format == BlockFormat::Bc1 ? Use::Bc1 : Use::Bc7);
    if (!image) return 0;
    image->blocks = format;
    const std::byte* from = levels.data();
    for (int level = 0; level < count; ++level) {
        const Rect area = level_size(level);
        const size_t row = row_bytes(area);
        if (!send(*image, level, area, 4, row, [&](std::byte* out, int first, int rows) { std::memcpy(out, from + size_t(first) * row, size_t(rows) * row); })) {
            release_image(std::move(image));
            return 0;
        }
        from += bytes(area);
    }
    return textures_.add(std::move(image));
}

void CanvasCore::destroy_texture(TextureId id) {
    if (Image* image = textures_.find(id); image && image->pass == pass_serial_) flush();
    if (auto image = textures_.take(id)) release_image(std::move(image));
}

LayerId CanvasCore::create_layer(int guest_w, int guest_h, int scale) {
    if (lost_ || guest_w <= 0 || guest_h <= 0 || scale <= 0 || guest_w > 65536 / scale || guest_h > 65536 / scale) return 0;
    auto image = make_image(guest_w * scale, guest_h * scale, 1, Use::Target);
    if (!image) return 0;
    image->scale = scale;
    return layers_.add(std::move(image));
}

void CanvasCore::destroy_layer(LayerId id) {
    Image* image = layers_.find(id);
    if (!image) return;
    if (pass_.target == image || image->pass == pass_serial_) flush();
    release_image(layers_.take(id));
}

void CanvasCore::begin(Image& target) {
    if (pass_.target == &target) return;
    flush();
    pass_.target = &target;
    pass_.w = target.w;
    pass_.h = target.h;
    pass_.clear = !target.defined;
    target.defined = true;
}

void CanvasCore::flush() {
    if (!pass_.target) return;
    if (!lost_ && (pass_.clear || !pass_.batches.empty())) {
        render(pass_);
        frame_.draws += uint32_t(pass_.batches.size());
        streamed_ += pass_.instances.size() * sizeof(Instance);
    }
    pass_.target = nullptr;
    pass_.instances.clear();
    pass_.batches.clear();
    ++pass_serial_;
}

void CanvasCore::limit_stream() { // a long time without present() must not grow the streaming memory without bound
    if (streamed_ < kFrameStreamLimit) return;
    flush();
    submit();
    streamed_ = 0;
}

void CanvasCore::prepare_source(Image& image) {
    if (!image.defined) {
        clear_image(image);
        image.defined = true;
        image.stale_mips = image.levels > 1;
    }
    if (image.stale_mips) {
        build_mips(image);
        image.stale_mips = false;
    }
}

void CanvasCore::quad(Image* image, const Stream* pixels, uint32_t row_words, RectF source, RectF dest, Span clip,
                      uint32_t tint, Blend blend, Kind kind, PixelFormat format) {
    if (!(dest.w > 0 && dest.h > 0)) return;
    const int x0 = std::max({first_pixel(dest.x), clip.x0, 0}), y0 = std::max({first_pixel(dest.y), clip.y0, 0});
    const int x1 = std::min({first_pixel(double(dest.x) + dest.w), clip.x1, pass_.w});
    const int y1 = std::min({first_pixel(double(dest.y) + dest.h), clip.y1, pass_.h});
    if (x1 <= x0 || y1 <= y0) return;

    Instance instance{.rect = {float(x0), float(y0), float(x1), float(y1)}, .map = {}, .bounds = {}, .tint = tint, .mode = 0, .extent = {}};
    uint32_t slot = 0, last_level = 0;
    Batch* batch = pass_.batches.empty() ? nullptr : &pass_.batches.back();
    if (kind != Kind::Solid) {
        const double step_x = double(source.w) / dest.w, step_y = double(source.h) / dest.h;
        const double map_x = source.x - dest.x * step_x, map_y = source.y - dest.y * step_y;
        const int limit_w = image ? image->w : int(source.w), limit_h = image ? image->h : int(source.h);
        const double left = std::max(0.0, std::floor(double(std::min(source.x, source.x + source.w))));
        const double top = std::max(0.0, std::floor(double(std::min(source.y, source.y + source.h))));
        const double right = std::min(double(limit_w), std::ceil(double(std::max(source.x, source.x + source.w))));
        const double bottom = std::min(double(limit_h), std::ceil(double(std::max(source.y, source.y + source.h))));
        if (!(right > left && bottom > top)) return;
        const auto whole = [](double v) { return v == std::floor(v); };
        if (kind == Kind::Area && std::abs(step_x) == 1 && std::abs(step_y) == 1 && whole(map_x) && whole(map_y))
            kind = Kind::Nearest;
        const double map[] = {map_x, map_y, step_x, step_y}, bounds[] = {left, top, right, bottom};
        std::copy(std::begin(map), std::end(map), instance.map);
        std::copy(std::begin(bounds), std::end(bounds), instance.bounds);
    }
    if (image) {
        const bool present = batch && image->batch == batch_serial_;
        if (batch && !present && batch->image_count == kImageSlots) batch = nullptr;
        instance.extent[0] = uint32_t(image->w);
        instance.extent[1] = uint32_t(image->h);
        last_level = uint32_t(image->levels - 1);
        image->pass = pass_serial_;
    } else if (pixels) {
        if (batch && batch->stream && batch->stream != pixels->buffer) batch = nullptr;
        instance.extent[0] = pixels->offset / 4;
        instance.extent[1] = row_words;
    }
    if (!batch) {
        batch = &pass_.batches.emplace_back();
        batch->first = uint32_t(pass_.instances.size());
        ++batch_serial_;
    }
    if (image) {
        if (image->batch != batch_serial_) {
            image->batch = batch_serial_;
            image->slot = batch->image_count;
            batch->images[batch->image_count++] = image;
        }
        slot = image->slot;
    } else if (pixels) {
        batch->stream = pixels->buffer;
    }
    instance.mode = slot | uint32_t(kind) << 4 | uint32_t(blend) << 7 | uint32_t(format) << 9 | last_level << 12;
    pass_.instances.push_back(instance);
    ++batch->count;
}

void CanvasCore::upload_layer(LayerId id, Rect rect, const void* pixels, size_t stride, PixelFormat format, bool smooth) {
    Image* layer = layers_.find(id);
    if (lost_ || !layer) return;
    const int bpp = bytes_per_pixel(format);
    auto* bytes = static_cast<const std::byte*>(pixels);
    if (!clip_upload(rect, layer->w / layer->scale, layer->h / layer->scale, bytes, stride, bpp)) return;
    limit_stream();
    const size_t used = size_t(rect.w) * size_t(bpp), row = (used + 3) & ~size_t(3);
    const Stream s = stream(row * size_t(rect.h));
    if (!s.data) return;
    if (stride == row) std::memcpy(s.data, bytes, row * size_t(rect.h - 1) + used);
    else for (int y = 0; y < rect.h; ++y) std::memcpy(s.data + size_t(y) * row, bytes + size_t(y) * stride, used);
    streamed_ += row * size_t(rect.h);
    frame_.uploaded_bytes += row * size_t(rect.h);
    begin(*layer);
    const float k = float(layer->scale);
    quad(nullptr, &s, uint32_t(row / 4), {0, 0, float(rect.w), float(rect.h)},
         {float(rect.x) * k, float(rect.y) * k, float(rect.w) * k, float(rect.h) * k}, kNoClip, 0xffffffff, Blend::Opaque,
         smooth && layer->scale > 1 ? Kind::StreamSmooth : Kind::Stream, format);
}

void CanvasCore::copy_layer(LayerId dst_id, int dx, int dy, LayerId src_id, Rect r) {
    Image *dst = layers_.find(dst_id), *src = layers_.find(src_id);
    if (lost_ || !dst || !src || r.w <= 0 || r.h <= 0) return;
    const int x0 = std::max(r.x, 0), y0 = std::max(r.y, 0);
    const int w = int(std::min<int64_t>(int64_t(r.x) + r.w, src->w / src->scale)) - x0;
    const int h = int(std::min<int64_t>(int64_t(r.y) + r.h, src->h / src->scale)) - y0;
    if (w <= 0 || h <= 0) return;
    dx += x0 - r.x;
    dy += y0 - r.y;
    limit_stream();
    const float from = float(src->scale), to = float(dst->scale);
    RectF source{float(x0) * from, float(y0) * from, float(w) * from, float(h) * from};
    const RectF dest{float(dx) * to, float(dy) * to, float(w) * to, float(h) * to};
    if (!src->defined) begin(*src); // its first pass clears it
    if (dst == src) {
        if (dx == x0 && dy == y0) return;
        if (!scratch_ || scratch_->w < src->w || scratch_->h < src->h) {
            const int sw = std::max(src->w, scratch_ ? scratch_->w : 0), sh = std::max(src->h, scratch_ ? scratch_->h : 0);
            flush();
            if (scratch_) release_image(std::move(scratch_));
            scratch_ = make_image(sw, sh, 1, Use::Target);
            if (!scratch_) return;
        }
        scratch_idle_ = 0;
        scratch_->defined = true; // the part read below is always written first
        const RectF parked{0, 0, source.w, source.h};
        begin(*scratch_);
        quad(src, nullptr, 0, source, parked, kNoClip, 0xffffffff, Blend::Opaque, Kind::Nearest);
        src = scratch_.get();
        source = parked;
    }
    begin(*dst);
    quad(src, nullptr, 0, source, dest, kNoClip, 0xffffffff, Blend::Opaque, from > to ? Kind::Area : Kind::Nearest);
}

void CanvasCore::draw(LayerId id, std::span<const SpriteDraw> sprites) {
    Image* layer = layers_.find(id);
    if (lost_ || !layer || sprites.empty()) return;
    limit_stream();
    begin(*layer);
    const int k = layer->scale;
    const float s = float(k);
    for (const SpriteDraw& d : sprites) {
        Image* image = nullptr;
        if (d.texture) {
            image = textures_.find(d.texture);
            if (!image) continue;
            prepare_source(*image);
        }
        Span clip = kNoClip;
        if (d.clip.w != 0) {
            const auto edge = [k](int64_t v) { return int(std::clamp<int64_t>(v * k, 0, INT32_MAX)); };
            clip = {edge(d.clip.x), edge(d.clip.y), edge(int64_t(d.clip.x) + d.clip.w), edge(int64_t(d.clip.y) + d.clip.h)};
        }
        quad(image, nullptr, 0, d.source, {d.dest.x * s, d.dest.y * s, d.dest.w * s, d.dest.h * s}, clip, d.color, d.blend,
             !image ? Kind::Solid : d.linear ? Kind::Linear : Kind::Nearest);
    }
}

void CanvasCore::window_quads(std::span<const PresentQuad> quads) {
    for (const PresentQuad& q : quads) {
        Image* image = q.layer ? layers_.find(q.layer) : textures_.find(q.texture);
        if (!image) continue;
        const float k = q.layer ? float(image->scale) : 1.f;
        quad(image, nullptr, 0, {q.source.x * k, q.source.y * k, q.source.w * k, q.source.h * k}, present_rect(q), kNoClip,
             0xffffffff, q.blend, q.filter == Filter::Nearest ? Kind::Nearest : Kind::Area);
    }
}

void CanvasCore::present(std::span<const PresentQuad> quads) {
    if (lost_) return;
    for (const PresentQuad& q : quads) {
        if (Image* layer = layers_.find(q.layer); layer && !layer->defined) begin(*layer);
        else if (Image* texture = q.layer ? nullptr : textures_.find(q.texture)) prepare_source(*texture);
    }
    flush();
    stats_.waited_ms = 0;
    last_present_.assign(quads.begin(), quads.end());
    int w = 0, h = 0;
    if (begin_present(w, h)) {
        window_w_ = pass_.w = w;
        window_h_ = pass_.h = h;
        pass_.clear = true;
        window_quads(quads);
        end_present(pass_);
        frame_.draws += uint32_t(pass_.batches.size());
        pass_.instances.clear();
        pass_.batches.clear();
        ++pass_serial_;
    } else {
        window_size(window_w_, window_h_);
        if (!lost_) submit();
    }
    end_frame();
}

void CanvasCore::end_frame() {
    stats_.draws = frame_.draws;
    stats_.uploaded_bytes = frame_.uploaded_bytes;
    frame_ = {};
    streamed_ = 0;
    if (scratch_ && ++scratch_idle_ > kIdleFrames) release_image(std::move(scratch_));
}

std::vector<uint32_t> CanvasCore::read_window(int& w, int& h) {
    w = window_w_;
    h = window_h_;
    if (lost_ || w <= 0 || h <= 0) { w = h = 0; return {}; }
    auto image = make_image(w, h, 1, Use::Target);
    if (!image) { w = h = 0; return {}; }
    begin(*image);
    window_quads(last_present_);
    flush();
    std::vector<uint32_t> out(size_t(w) * size_t(h));
    if (!read_image(*image, out.data())) { w = h = 0; out.clear(); }
    release_image(std::move(image));
    return out;
}

std::vector<uint32_t> CanvasCore::read_layer(LayerId id, int& w, int& h) {
    w = h = 0;
    Image* layer = layers_.find(id);
    if (lost_ || !layer) return {};
    if (!layer->defined) begin(*layer);
    flush();
    std::vector<uint32_t> out(size_t(layer->w) * size_t(layer->h));
    if (!read_image(*layer, out.data())) return {};
    w = layer->w;
    h = layer->h;
    return out;
}

void CanvasCore::drop_images() {
    pass_ = {};
    const auto release = [this](std::unique_ptr<Image> image) { release_image(std::move(image)); };
    textures_.drain(release);
    layers_.drain(release);
    if (scratch_) release(std::move(scratch_));
}
} // namespace pc2::render
