#include "formats/font.h"

namespace pc2::formats {
std::optional<Font> parse_font(Bytes file, std::string& error) {
    Reader r(file);
    Font out;
    for (auto& g : out.glyphs) g.width = r.read<uint8_t>() / 2; // stored as bytes of a 16-bit row
    for (auto& g : out.glyphs) g.height = r.read<uint8_t>();
    for (auto& g : out.glyphs) g.x = r.read<uint8_t>();
    for (auto& g : out.glyphs) g.y = r.read<uint8_t>();
    Reader sizes(r.take(2 * Font::kCount));
    for (auto& g : out.glyphs) g.advance = r.read<uint8_t>();
    out.line_height = r.read<uint16_t>();
    out.baseline = r.read<int16_t>();
    for (auto& g : out.glyphs) {
        const int size = sizes.read<int16_t>();
        g.data = r.take(size < 0 ? file.size() + 1 : size_t(size));
        if (g.width > 128 || g.height > 128) { error = "font glyph is larger than the game accepts"; return {}; }
    }
    if (!r.ok()) { error = "font is truncated"; return {}; }
    if (out.baseline == 0) out.baseline = out.glyphs['I' - Font::kFirst].y + out.glyphs['I' - Font::kFirst].height;
    return out;
}

std::optional<Image> decode_glyph(const Glyph& g) {
    Image out{g.width, g.height, std::vector<uint32_t>(size_t(g.width) * size_t(g.height))};
    Reader r(g.data);
    for (int y = 0; y < g.height; ++y)
        for (int x = 0; x < g.width;) {
            const auto level = r.read<uint8_t>();
            if (level == 0) { x += r.read<uint8_t>(); if (!r.ok()) return {}; continue; }
            if (level > 15) return {};
            out.rgba[size_t(y) * size_t(g.width) + size_t(x++)] = 0xffffffu | uint32_t(level * 17) << 24;
        }
    if (!r.ok()) return {};
    return out;
}
} // namespace pc2::formats
