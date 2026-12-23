#pragma once
// .spr images and the pixel encodings shared by sprites, animations and pictures.
//
// PixelView describes encoded pixels wherever they are: in a file or in the guest's memory. content_hash() gives the
// same value for both, which is how in-memory sprites are matched with replacement art.
#include <cstdint>
#include <optional>
#include <string>
#include <vector>
#include "formats/reader.h"

namespace pc2::formats {
inline constexpr int kMaxPixels = 1 << 25; // four times the largest shipped picture (4096x2048)

enum PixelFlags : uint8_t {
    kRle = 0x01,     // transparent runs are stored as key + length, restarting on every row
    kKeyed = 0x02,   // pixels equal to key are transparent
    kOffset = 0x04,  // x/y are valid; otherwise the engine ignores them
    kAlpha = 0x10,   // every pixel carries a coverage level; level 0 starts a transparent run
};

struct SpriteInfo {
    uint8_t flags = 0;
    uint8_t bpp = 0;                          // 8 or 16
    int width = 0, height = 0;                // pixels
    int x = 0, y = 0;                         // where the trimmed image sits inside the canvas
    int source_x = 0, source_y = 0;           // position in the artist's sheet; the engine never reads it
    int canvas_width = 0, canvas_height = 0;  // size before trimming
    uint32_t key = 0;                         // palette index or RGB555 colour
};

struct PixelView {
    uint8_t flags = 0;
    uint8_t bpp = 0;          // 8, 16, and for pictures 24 or 32 (B, G, R[, unused])
    int width = 0, height = 0;
    uint16_t key = 0;
    Bytes data;
};

// One of the two tables is needed for 8-bit pixels.
struct Colors {
    Bytes bgr{};                       // 256 B,G,R triples from the file
    const uint16_t* table = nullptr;   // the engine's converted palette (palette object + 4)
    bool table_is_565 = false;         // palette object + 0x208
    bool pixels_are_565 = false;       // 16-bit pixels already converted by the engine for a 565 display
};

struct Image {
    int width = 0, height = 0;
    std::vector<uint32_t> rgba; // R in the low byte, straight alpha, transparent pixels are 0
};

struct Sprite {
    SpriteInfo info;
    PixelView pixels;
    Colors colors;
};

// The result points into the input. Fails on truncated or contradictory data.
std::optional<Sprite> parse_sprite(Bytes file, std::string& error);
// The 28-byte block that .spr and .ani share and that the engine keeps at object + 4.
SpriteInfo read_sprite_info(Reader&);
PixelView pixel_view(const SpriteInfo&, Bytes data);

// Empty when the data ends early or a dimension is out of range. used receives the encoded bytes consumed.
std::optional<Image> decode(const PixelView&, const Colors&, size_t* used = nullptr);

// Hash of what the player sees: size, position, RGB555 colour and coverage of every visible pixel. Independent of
// encoding, palette order and display format. 0 = the data is malformed.
uint64_t content_hash(const PixelView&, const Colors&);
} // namespace pc2::formats
