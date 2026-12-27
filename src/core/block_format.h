#pragma once
// Compressed pictures as graphics cards read them: blocks of 4x4 pixels.
#include <cstddef>
#include <cstdint>

namespace pc2 {
enum class BlockFormat : uint8_t {
    Bc7,    // 16 bytes, premultiplied alpha
    Bc1,    // 8 bytes, opaque
};
constexpr size_t block_bytes(BlockFormat f) { return f == BlockFormat::Bc1 ? 8 : 16; }
} // namespace pc2
