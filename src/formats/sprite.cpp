#include "formats/sprite.h"

namespace pc2::formats {
namespace {
constexpr int kOpaque = 15; // coverage levels are 0..15, stored multiplied by four

bool valid_size(const PixelView& v) {
    return v.width >= 0 && v.height >= 0 && (v.height == 0 || v.width <= kMaxPixels / v.height);
}

template <class T> T load(const uint8_t* p) { T v; std::memcpy(&v, p, sizeof(T)); return v; }

// Calls sink(index, colour, level) for every visible pixel, index counting row by row. Returns the bytes consumed,
// or nothing when the data ends early. A run longer than its row is cut there, as the engine's row counters do.
template <class Sink> std::optional<size_t> walk(const PixelView& v, Sink&& sink) {
    const uint8_t *p = v.data.data(), *const begin = p, *const end = p + v.data.size();
    if (!valid_size(v)) return {};

    if (v.flags & kAlpha || v.flags & kRle) {
        // Unit = colour, optionally preceded by a coverage field of the same size.
        auto rows = [&]<class T, bool alpha>() -> std::optional<size_t> {
            const T key = T(v.key);
            constexpr size_t unit = sizeof(T) * (alpha ? 2 : 1);
            for (int64_t row = 0; row < v.height; ++row) {
                const int64_t base = row * v.width;
                for (int x = 0; x < v.width;) {
                    if (size_t(end - p) < unit) return {};
                    const T first = load<T>(p);
                    p += sizeof(T);
                    const bool run = alpha ? first == 0 : first == key;
                    if (run) {
                        if (size_t(end - p) < sizeof(T)) return {};
                        x += load<T>(p);
                        p += sizeof(T);
                    } else if constexpr (alpha) {
                        const int level = (sizeof(T) == 1 ? first : first >> 8) >> 2;
                        if (level > kOpaque) return {};
                        if (level) sink(uint32_t(base + x), uint32_t(load<T>(p)), level);
                        p += sizeof(T);
                        ++x;
                    } else {
                        sink(uint32_t(base + x), uint32_t(first), kOpaque);
                        ++x;
                    }
                }
            }
            return size_t(p - begin);
        };
        if (v.bpp == 8) return v.flags & kAlpha ? rows.template operator()<uint8_t, true>() : rows.template operator()<uint8_t, false>();
        if (v.bpp == 16) return v.flags & kAlpha ? rows.template operator()<uint16_t, true>() : rows.template operator()<uint16_t, false>();
        return {};
    }

    const size_t count = size_t(v.width) * size_t(v.height), pixel = v.bpp / 8u;
    if (v.data.size() / (pixel ? pixel : 1) < count) return {};
    auto raw = [&](auto fetch) {
        const bool keyed = v.flags & kKeyed;
        const uint32_t key = v.bpp == 8 ? v.key & 0xff : v.key;
        for (size_t i = 0; i < count; ++i, p += pixel)
            if (const uint32_t c = fetch(p); !keyed || c != key) sink(uint32_t(i), c, kOpaque);
        return count * pixel;
    };
    switch (v.bpp) {
    case 8: return raw([](const uint8_t* q) { return uint32_t(*q); });
    case 16: return raw([](const uint8_t* q) { return uint32_t(load<uint16_t>(q)); });
    case 24: case 32: return raw([](const uint8_t* q) { return uint32_t(q[0] | q[1] << 8 | q[2] << 16); });
    }
    return {};
}

uint32_t to_555(uint32_t c, bool is_565) { return is_565 ? (c >> 1 & 0x7fe0) | (c & 0x1f) : c & 0x7fff; }
uint32_t bgr_to_555(uint32_t b, uint32_t g, uint32_t r) { return (r >> 3) << 10 | (g >> 3) << 5 | b >> 3; }

// Colour tables for 8-bit pixels: rgb555 for hashing and matching, rgba for display.
bool build_555(const Colors& colors, uint32_t (&out)[256]) {
    if (colors.bgr.size() >= 768) {
        for (size_t i = 0; i < 256; ++i) out[i] = bgr_to_555(colors.bgr[3 * i], colors.bgr[3 * i + 1], colors.bgr[3 * i + 2]);
    } else if (colors.table) {
        for (size_t i = 0; i < 256; ++i) out[i] = to_555(colors.table[i], colors.table_is_565);
    } else return false;
    return true;
}

uint32_t rgba_from_555(uint32_t c) {
    auto wide = [](uint32_t v) { return v << 3 | v >> 2; };
    return wide(c >> 10 & 31) | wide(c >> 5 & 31) << 8 | wide(c & 31) << 16;
}

uint64_t mix(uint64_t x) {
    x *= 0x9e3779b97f4a7c15u;
    x ^= x >> 32;
    x *= 0xd6e8feb86659fd93u;
    return x ^ x >> 32;
}

// Resolves a stored colour to rgb555 for every pixel depth.
template <class Use> auto with_555(const PixelView& v, const Colors& colors, const uint32_t (&palette)[256], Use&& use) {
    if (v.bpp == 8) return use([&](uint32_t c) { return palette[c]; });
    if (v.bpp == 16) return use([is_565 = colors.pixels_are_565](uint32_t c) { return to_555(c, is_565); });
    return use([](uint32_t c) { return bgr_to_555(c & 255, c >> 8 & 255, c >> 16); });
}
} // namespace

SpriteInfo read_sprite_info(Reader& r) {
    SpriteInfo info;
    info.flags = r.read<uint8_t>();
    info.bpp = r.read<uint8_t>();
    const int row = r.read<int16_t>(); // pixels, or bytes for 16-bit images
    info.width = info.bpp > 8 ? row / 2 : row;
    info.height = r.read<int16_t>();
    info.x = r.read<int16_t>();
    info.y = r.read<int16_t>();
    info.source_x = r.read<int16_t>();
    info.source_y = r.read<int16_t>();
    info.canvas_width = r.read<uint16_t>();
    info.canvas_height = r.read<uint16_t>();
    r.skip(2); // alignment
    r.skip(4); // data size again
    info.key = r.read<uint32_t>();
    return info;
}

PixelView pixel_view(const SpriteInfo& info, Bytes data) {
    return {info.flags, info.bpp, info.width, info.height, uint16_t(info.bpp == 8 ? info.key & 0xff : info.key), data};
}

std::optional<Sprite> parse_sprite(Bytes file, std::string& error) {
    auto fail = [&](std::string_view what) { error = what; return std::nullopt; };
    Reader r(file);
    const auto size = r.read<uint32_t>();
    const auto stored_bpp = r.read<uint8_t>();
    Sprite out;
    out.info = read_sprite_info(r);
    if (!r.ok()) return fail("sprite header is truncated");
    // Bit 7 (several palettes) and bit 6 (index into palette.db) exist in the loader; no shipped file uses them.
    if (stored_bpp & 0xc0) return fail("sprites with multiple or shared palettes are not supported");
    if ((out.info.bpp != 8 && out.info.bpp != 16) || stored_bpp != out.info.bpp) return fail("unknown sprite pixel depth");
    if (out.info.width < 0 || out.info.height < 0) return fail("sprite has negative dimensions");
    out.pixels = pixel_view(out.info, r.take(size));
    if (out.info.bpp == 8) out.colors.bgr = r.take(768);
    if (!r.ok()) return fail("sprite data is truncated");
    return out;
}

std::optional<Image> decode(const PixelView& v, const Colors& colors, size_t* used) {
    uint32_t palette[256];
    if (!valid_size(v) || (v.bpp == 8 && !build_555(colors, palette))) return {};
    // Without this a tiny file could ask for the largest canvas: every row needs at least one run per 255/65535 pixels.
    const size_t per_unit = v.bpp == 8 ? 255 : 65535;
    if (v.flags & (kRle | kAlpha) && size_t(v.width) * size_t(v.height) / per_unit > v.data.size()) return {};

    if (v.bpp == 8 && colors.bgr.size() >= 768)
        for (size_t i = 0; i < 256; ++i) palette[i] = colors.bgr[3 * i + 2] | colors.bgr[3 * i + 1] << 8 | colors.bgr[3 * i] << 16;
    else if (v.bpp == 8)
        for (uint32_t& c : palette) c = rgba_from_555(c);

    Image out{v.width, v.height, std::vector<uint32_t>(size_t(v.width) * size_t(v.height))};
    uint32_t* const rgba = out.rgba.data();
    std::optional<size_t> size;
    if (v.bpp == 8) size = walk(v, [&](uint32_t i, uint32_t c, int level) { rgba[i] = palette[c] | uint32_t(level * 17) << 24; });
    else if (v.bpp == 16) size = walk(v, [&](uint32_t i, uint32_t c, int level) { rgba[i] = rgba_from_555(to_555(c, colors.pixels_are_565)) | uint32_t(level * 17) << 24; });
    else size = walk(v, [&](uint32_t i, uint32_t c, int) { rgba[i] = c >> 16 | (c & 0xff00) | (c & 0xff) << 16 | 0xff000000u; });
    if (!size) return {};
    if (used) *used = *size;
    return out;
}

uint64_t content_hash(const PixelView& v, const Colors& colors) {
    uint32_t palette[256];
    if (v.bpp == 8 && !build_555(colors, palette)) return 0;
    uint64_t sum = 0; // order-independent, so transparent runs cost nothing
    const bool ok = with_555(v, colors, palette, [&](auto color) {
        return walk(v, [&](uint32_t i, uint32_t c, int level) { sum += mix(uint64_t(i) << 32 | uint32_t(level) << 16 | color(c)); }).has_value();
    });
    if (!ok) return 0;
    const uint64_t hash = mix(sum ^ mix(uint64_t(v.width) << 32 | uint32_t(v.height) | 1ull << 63));
    return hash ? hash : 1;
}
} // namespace pc2::formats
