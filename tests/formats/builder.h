#pragma once
// Builds synthetic files. Nothing here is derived from the game's data.
#include <cstdint>
#include <functional>
#include <gtest/gtest.h>
#include <string>
#include <string_view>
#include <vector>
#include "formats/reader.h"

namespace pc2::formats {
class Builder {
public:
    std::vector<uint8_t> bytes;

    template <class T> Builder& put(std::type_identity_t<T> value) { const auto* p = reinterpret_cast<const uint8_t*>(&value); bytes.insert(bytes.end(), p, p + sizeof(T)); return *this; }
    Builder& u8(int v) { return put<uint8_t>(uint8_t(v)); }
    Builder& u16(int v) { return put<uint16_t>(uint16_t(v)); }
    Builder& u32(uint32_t v) { return put<uint32_t>(v); }
    Builder& raw(Bytes b) { bytes.insert(bytes.end(), b.begin(), b.end()); return *this; }
    Builder& text(std::string_view s, size_t size) { for (size_t i = 0; i < size; ++i) u8(i < s.size() ? s[i] : 0); return *this; }
    Builder& zeros(size_t n) { bytes.insert(bytes.end(), n, 0); return *this; }
};

struct PackedFile { std::string name; std::vector<uint8_t> data; };

inline std::vector<uint8_t> make_archive(const std::vector<PackedFile>& files, const std::function<void(std::vector<uint8_t>&)>& edit_directory = {}, uint32_t version = 100, uint32_t scrambled = 1) {
    Builder directory, names, payload;
    const uint32_t name_bytes = [&] { size_t n = 0; for (const auto& f : files) n += f.name.size() + 1; return uint32_t(n); }();
    const uint32_t directory_size = uint32_t(4 + 20 * files.size()) + name_bytes;
    directory.u32(uint32_t(files.size()));
    for (const auto& f : files) {
        directory.put<uint64_t>(0).u32(uint32_t(f.data.size())).u32(directory_size + uint32_t(payload.bytes.size())).u32(uint32_t(names.bytes.size()));
        names.text(f.name, f.name.size() + 1);
        payload.raw(f.data);
    }
    directory.raw(names.bytes);
    if (edit_directory) edit_directory(directory.bytes);
    for (size_t i = 0; i < directory.bytes.size(); ++i) directory.bytes[i] = uint8_t((directory.bytes[i] ^ 0xaa) + i);
    return Builder().text("ResourceFile-ID-7654\n\r\x1a", 0x20).text("Created:today", 0x40).u32(directory_size).u32(version).u32(scrambled).raw(directory.bytes).raw(payload.bytes).bytes;
}

inline std::vector<uint8_t> gray_palette() {
    std::vector<uint8_t> out(768);
    for (size_t i = 0; i < 768; ++i) out[i] = uint8_t(i / 3);
    return out;
}

// width in pixels; the row field of 16-bit images is stored in bytes.
inline Builder& sprite_info(Builder& b, int flags, int bpp, int width, int height, uint32_t size, uint32_t key, int x = 0, int y = 0) {
    return b.u8(flags).u8(bpp).u16(bpp > 8 ? width * 2 : width).u16(height).u16(x).u16(y).u16(0).u16(0).u16(width + x).u16(height + y).u16(0xcdcd).u32(size).u32(key);
}

inline std::vector<uint8_t> make_sprite(int flags, int bpp, int width, int height, Bytes pixels, uint32_t key = 0) {
    Builder b;
    b.u32(uint32_t(pixels.size())).u8(bpp);
    sprite_info(b, flags, bpp, width, height, uint32_t(pixels.size()), key).raw(pixels);
    if (bpp == 8) b.raw(gray_palette());
    return b.bytes;
}

// Every proper prefix must be rejected, and arbitrary damage must never read out of bounds (run under ASan).
template <class Parse> void expect_robust(const std::vector<uint8_t>& good, Parse parse) {
    ASSERT_TRUE(parse(Bytes(good)));
    for (size_t n = 0; n < good.size(); ++n) {
        const std::vector<uint8_t> cut(good.begin(), good.begin() + long(n)); // exact allocation, so ASan sees any overrun
        EXPECT_FALSE(parse(Bytes(cut))) << "accepted a file cut at byte " << n;
    }
    uint32_t random = 0x1234567;
    for (int round = 0; round < 20000; ++round) {
        std::vector<uint8_t> bad = good;
        for (int k = 0; k <= round % 3; ++k) {
            random ^= random << 13; random ^= random >> 17; random ^= random << 5;
            bad[random % std::min<size_t>(bad.size(), 512)] = uint8_t(random >> 24);
        }
        parse(Bytes(bad));
    }
}
} // namespace pc2::formats
