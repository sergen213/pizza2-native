#pragma once
// Tables and maps: language.ldf, palette.db, isodaten.idx, city and restaurant .iso maps, .sty styles, and the
// headers of the sound and movie files.
#include <array>
#include <optional>
#include <string>
#include <vector>
#include "formats/reader.h"

namespace pc2::formats {
// Interface strings in file order (Windows code page of the edition); the game addresses them by index.
std::optional<std::vector<std::string_view>> parse_language(Bytes file, std::string& error);

// Palettes of 256 B,G,R triples.
std::optional<std::vector<Bytes>> parse_palette_db(Bytes file, std::string& error);

struct IsoAnimation { std::array<uint8_t, 4> fields{}; std::string name; };
struct IsoSprite {
    uint8_t kind = 0;                               // 0 = invisible marker such as EXIT.SPR, 1 = drawable
    std::string name;
    // Companion sprites drawn at the same place. In shadow and glow the palette index itself is the brightness.
    bool light = false;                             // NAME.L.SPR: lit windows, shown when it gets dark
    bool shadow = false;                            // NAME.S.SPR: ground shadow
    bool glow = false;                              // NAME.M.SPR: raises the brightness of what it covers
    std::vector<IsoAnimation> animations;
};
std::optional<std::vector<IsoSprite>> parse_iso_index(Bytes file, std::string& error);

struct IsoLayer { int32_t sprite = -1; std::string name; }; // index into isodaten.idx; -1 = none
struct IsoTile {
    int32_t cell = 0;                 // row * columns + column
    int32_t id = 0;                   // repeats the cell number
    uint16_t word = 0;                // offsets in the engine's 0x3c-byte cell are kept in the names
    std::array<int32_t, 5> fields{};  // file order: +0x30, +0x34, +0x38, +0x28, +0x1c
    std::array<uint8_t, 4> bytes{};   // +0x2c..+0x2f
    IsoLayer ground, object;          // +0x04 and +0x10
};
struct IsoPathNode { uint8_t used = 0; uint16_t id = 0; uint8_t type = 0; int32_t cell = 0, x = 0, y = 0; std::array<uint16_t, 8> links{}; uint8_t extra = 0; };
struct IsoMap {
    int tile_width = 0, tile_height = 0, columns = 0, rows = 0;
    std::string background;
    std::vector<IsoPathNode> nodes[2]; // two navigation graphs
    std::vector<IsoTile> tiles;        // non-empty cells only
};
std::optional<IsoMap> parse_iso_map(Bytes file, std::string& error);

struct IsoStyle { std::string background; std::vector<std::pair<int32_t, int32_t>> cells; }; // cell -> object sprite
std::optional<IsoStyle> parse_iso_style(Bytes file, std::string& error);

struct WaveInfo { int format = 0, channels = 0, rate = 0, block_align = 0, bits = 0; uint32_t samples = 0; Bytes data; }; // format 1 = PCM, 0x11 = IMA ADPCM
std::optional<WaveInfo> parse_wave(Bytes file, std::string& error);

struct BinkInfo { int width = 0, height = 0; uint32_t frames = 0, rate = 0, rate_divisor = 1, audio_tracks = 0; };
std::optional<BinkInfo> parse_bink(Bytes file, std::string& error);
} // namespace pc2::formats
