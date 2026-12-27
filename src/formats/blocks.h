#pragma once
// Pictures of a finished art pack: blocks for the graphics card with all mipmap levels, premultiplied. BC7, and BC1 for large opaque ones.
//
// File (.bc7, .bc1): the 8 bytes "PC2-BC7\n" or "PC2-BC1\n", width and height as 32-bit little-endian numbers, then one zstd frame that knows its size and has a checksum.
// It holds the levels from the full size down to 1x1 without gaps, each (w + 3) / 4 * ((h + 3) / 4) blocks of 16 bytes, or of 8 for BC1.
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include "core/block_format.h"
#include "formats/sprite.h"

namespace pc2::formats {
struct BlockPicture {
    int width = 0, height = 0;
    size_t size = 0;                        // bytes of all levels; 0 = no picture
    std::shared_ptr<std::byte[]> levels;
    BlockFormat format = BlockFormat::Bc7;
};
size_t blocks_size(int width, int height, BlockFormat = BlockFormat::Bc7);     // of all levels
bool read_blocks(const std::filesystem::path&, BlockPicture&, std::string& error);
bool write_blocks(const std::filesystem::path&, const BlockPicture&, int zstd_level, std::string& error);
void decode_bc7_block(const std::byte* block, uint32_t (&rgba)[16]);
void decode_bc1_block(const std::byte* block, uint32_t (&rgba)[16]); // cards may differ from it by a few steps between the two colours
void leave_out_levels(BlockPicture&, int side);      // the largest ones, until no side is longer
Image decode_blocks(const BlockPicture&);               // the first level with straight alpha, for a card without them and for changes of its colours
} // namespace pc2::formats
