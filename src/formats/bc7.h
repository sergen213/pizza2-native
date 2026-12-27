#pragma once
// Pictures of a finished art pack: BC7 blocks for the graphics card with all mipmap levels, premultiplied.
//
// File (.bc7): the 8 bytes "PC2-BC7\n", width and height as 32-bit little-endian numbers, then one zstd frame that knows its size and has a checksum.
// It holds the levels from the full size down to 1x1 without gaps, each (w + 3) / 4 * ((h + 3) / 4) blocks of 16 bytes.
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include "formats/sprite.h"

namespace pc2::formats {
struct Bc7 {
    int width = 0, height = 0;
    size_t size = 0;                        // bytes of all levels; 0 = no picture
    std::shared_ptr<std::byte[]> levels;
};
size_t bc7_size(int width, int height);     // of all levels
bool read_bc7(const std::filesystem::path&, Bc7&, std::string& error);
bool write_bc7(const std::filesystem::path&, const Bc7&, int zstd_level, std::string& error);
void decode_bc7_block(const std::byte* block, uint32_t (&rgba)[16]);
void leave_out_levels(Bc7&, int side);      // the largest ones, until no side is longer
Image decode_bc7(const Bc7&);               // the first level with straight alpha, for a card without BC7 and for changes of its colours
} // namespace pc2::formats
