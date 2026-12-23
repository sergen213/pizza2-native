#pragma once
// Full-size pictures: TGA and PCX, decoded to the top-down layout the engine keeps in memory (0x535fc0).
#include "formats/sprite.h"

namespace pc2::formats {
struct Picture {
    int width = 0, height = 0, bpp = 0; // 8, 16 (RGB555), 24 or 32
    std::vector<uint8_t> data;          // rows top to bottom, no padding
    std::vector<uint8_t> palette;       // 768 bytes of B,G,R for 8-bit pictures

    PixelView pixels() const { return {0, uint8_t(bpp), width, height, 0, data}; }
    Colors colors() const { Colors c; c.bgr = palette; return c; }
};

std::optional<Picture> decode_tga(Bytes file, std::string& error);
std::optional<Picture> decode_pcx(Bytes file, std::string& error);
} // namespace pc2::formats
