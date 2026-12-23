#pragma once
// .fnt bitmap fonts: 224 glyphs for Windows-1252 codes 0x20..0xff with 4-bit coverage.
#include <array>
#include "formats/sprite.h"

namespace pc2::formats {
struct Glyph {
    int width = 0, height = 0; // pixels
    int x = 0, y = 0;          // from the pen position to the top-left pixel
    int advance = 0;
    Bytes data;
};

struct Font {
    static constexpr int kFirst = 0x20, kCount = 0xe0;
    std::array<Glyph, kCount> glyphs;
    int line_height = 0;
    int baseline = 0; // as 0x535180 computes it: y + height of 'I' when the file stores 0
};

std::optional<Font> parse_font(Bytes file, std::string& error); // points into the input
std::optional<Image> decode_glyph(const Glyph&);                // white with coverage in alpha
} // namespace pc2::formats
