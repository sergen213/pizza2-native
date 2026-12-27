#include "formats/blocks.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <format>
#include <vector>
#include <zstd.h>

namespace pc2::formats {
namespace {
constexpr const char* kMagic[] = {"PC2-BC7\n", "PC2-BC1\n"}; // by BlockFormat
constexpr size_t kHeader = 16;
constexpr int kLargest = 16384;
using File = std::unique_ptr<std::FILE, decltype([](std::FILE* f) { std::fclose(f); })>;

// The tables of the format, as in the Khronos data format specification.
struct Mode { uint8_t subsets, partition_bits, rotation_bits, selector_bits, color_bits, alpha_bits, own_p, shared_p, index_bits, second_index_bits; };
constexpr Mode kModes[8] = {
    {3, 4, 0, 0, 4, 0, 1, 0, 3, 0}, {2, 6, 0, 0, 6, 0, 0, 1, 3, 0}, {3, 6, 0, 0, 5, 0, 0, 0, 2, 0}, {2, 6, 0, 0, 7, 0, 1, 0, 2, 0},
    {1, 0, 2, 1, 5, 6, 0, 0, 2, 3}, {1, 0, 2, 0, 7, 8, 0, 0, 2, 2}, {1, 0, 0, 0, 7, 7, 1, 0, 4, 0}, {2, 6, 0, 0, 5, 5, 1, 0, 2, 0}};
constexpr uint8_t kWeights[5][16] = {{}, {}, {0, 21, 43, 64}, {0, 9, 18, 27, 37, 46, 55, 64}, {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64}};
constexpr uint16_t kTwo[64] = { // one bit for each pixel, from the lowest
    0xcccc, 0x8888, 0xeeee, 0xecc8, 0xc880, 0xfeec, 0xfec8, 0xec80, 0xc800, 0xffec, 0xfe80, 0xe800, 0xffe8, 0xff00, 0xfff0, 0xf000,
    0xf710, 0x008e, 0x7100, 0x08ce, 0x008c, 0x7310, 0x3100, 0x8cce, 0x088c, 0x3110, 0x6666, 0x366c, 0x17e8, 0x0ff0, 0x718e, 0x399c,
    0xaaaa, 0xf0f0, 0x5a5a, 0x33cc, 0x3c3c, 0x55aa, 0x9696, 0xa55a, 0x73ce, 0x13c8, 0x324c, 0x3bdc, 0x6996, 0xc33c, 0x9966, 0x0660,
    0x0272, 0x04e4, 0x4e40, 0x2720, 0xc936, 0x936c, 0x39c6, 0x639c, 0x9336, 0x9cc6, 0x817e, 0xe718, 0xccf0, 0x0fcc, 0x7744, 0xee22};
constexpr uint32_t kThree[64] = { // two bits
    0xaa685050, 0x6a5a5040, 0x5a5a4200, 0x5450a0a8, 0xa5a50000, 0xa0a05050, 0x5555a0a0, 0x5a5a5050, 0xaa550000, 0xaa555500, 0xaaaa5500,
    0x90909090, 0x94949494, 0xa4a4a4a4, 0xa9a59450, 0x2a0a4250, 0xa5945040, 0x0a425054, 0xa5a5a500, 0x55a0a0a0, 0xa8a85454, 0x6a6a4040,
    0xa4a45000, 0x1a1a0500, 0x0050a4a4, 0xaaa59090, 0x14696914, 0x69691400, 0xa08585a0, 0xaa821414, 0x50a4a450, 0x6a5a0200, 0xa9a58000,
    0x5090a0a8, 0xa8a09050, 0x24242424, 0x00aa5500, 0x24924924, 0x24499224, 0x50a50a50, 0x500aa550, 0xaaaa4444, 0x66660000, 0xa5a0a5a0,
    0x50a050a0, 0x69286928, 0x44aaaa44, 0x66666600, 0xaa444444, 0x54a854a8, 0x95809580, 0x96969600, 0xa85454a8, 0x80959580, 0xaa141414,
    0x96960000, 0xaaaa1414, 0xa05050a0, 0xa0a5a5a0, 0x96000000, 0x40804080, 0xa9a8a9a8, 0xaaaaaa44, 0x2a4a5254};
// The pixel of the second and third subset whose index has one bit less. In the first it is pixel 0.
constexpr uint8_t kAnchorOfTwo[64] = {
    15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 2, 8, 2, 2, 8, 8, 15, 2, 8, 2, 2, 8, 8, 2, 2,
    15, 15, 6, 8, 2, 8, 15, 15, 2, 8, 2, 2, 2, 15, 15, 6, 6, 2, 6, 8, 15, 15, 2, 2, 15, 15, 15, 15, 15, 2, 2, 15};
constexpr uint8_t kAnchorsOfThree[2][64] = {
    {3, 3, 15, 15, 8, 3, 15, 15, 8, 8, 6, 6, 6, 5, 3, 3, 3, 3, 8, 15, 3, 3, 6, 10, 5, 8, 8, 6, 8, 5, 15, 15,
     8, 15, 3, 5, 6, 10, 8, 15, 15, 3, 15, 5, 15, 15, 15, 15, 3, 15, 5, 5, 5, 8, 5, 10, 5, 10, 8, 13, 15, 12, 3, 3},
    {15, 8, 8, 3, 15, 15, 3, 8, 15, 15, 15, 15, 15, 15, 15, 8, 15, 8, 15, 3, 15, 8, 15, 8, 3, 15, 6, 10, 15, 15, 10, 8,
     15, 3, 15, 10, 10, 8, 9, 10, 6, 15, 8, 15, 3, 6, 6, 8, 15, 3, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 3, 15, 15, 8}};

template <class F> void each_level(int w, int h, BlockFormat f, F&& use) {
    for (;; w = std::max(1, w / 2), h = std::max(1, h / 2)) {
        use(size_t((w + 3) / 4) * size_t((h + 3) / 4) * block_bytes(f));
        if (w == 1 && h == 1) return;
    }
}
} // namespace

size_t blocks_size(int width, int height, BlockFormat f) {
    size_t sum = 0;
    each_level(width, height, f, [&](size_t bytes) { sum += bytes; });
    return sum;
}

bool read_blocks(const std::filesystem::path& path, BlockPicture& out, std::string& error) {
    out = {};
    const File file(std::fopen(path.c_str(), "rb"));
    if (!file) { error = std::strerror(errno); return false; }
    char head[kHeader];
    uint32_t w = 0, h = 0;
    const bool complete = std::fread(head, 1, kHeader, file.get()) == kHeader;
    const auto magic = std::ranges::find_if(kMagic, [&](const char* m) { return complete && !std::memcmp(head, m, 8); });
    if (magic == std::end(kMagic)) { error = "not a picture of blocks"; return false; }
    const auto format = BlockFormat(magic - kMagic);
    std::memcpy(&w, head + 8, 4);
    std::memcpy(&h, head + 12, 4);
    if (!w || !h || w > uint32_t(kLargest) || h > uint32_t(kLargest)) { error = "impossible size"; return false; }
    const size_t size = blocks_size(int(w), int(h), format);
    std::error_code ec;
    const auto length = std::filesystem::file_size(path, ec);
    if (ec || length <= kHeader || length > kHeader + ZSTD_compressBound(size)) { error = "impossible length"; return false; }
    std::vector<char> packed(size_t(length) - kHeader);
    if (std::fread(packed.data(), 1, packed.size(), file.get()) != packed.size()) { error = "the file ends early"; return false; }
    if (ZSTD_getFrameContentSize(packed.data(), packed.size()) != size) { error = "the data does not have the size of the picture"; return false; }
    auto levels = std::make_shared_for_overwrite<std::byte[]>(size);
    const size_t got = ZSTD_decompress(levels.get(), size, packed.data(), packed.size());
    if (ZSTD_isError(got)) { error = ZSTD_getErrorName(got); return false; }
    if (got != size) { error = "the data ends early"; return false; }
    out = {int(w), int(h), size, std::move(levels), format};
    return true;
}

bool write_blocks(const std::filesystem::path& path, const BlockPicture& picture, int zstd_level, std::string& error) {
    if (picture.width <= 0 || picture.height <= 0 || picture.width > kLargest || picture.height > kLargest || picture.size != blocks_size(picture.width, picture.height, picture.format)) {
        error = "not a complete picture";
        return false;
    }
    std::vector<char> data(kHeader + ZSTD_compressBound(picture.size));
    const uint32_t w = uint32_t(picture.width), h = uint32_t(picture.height);
    std::memcpy(data.data(), kMagic[size_t(picture.format)], 8);
    std::memcpy(data.data() + 8, &w, 4);
    std::memcpy(data.data() + 12, &h, 4);
    const std::unique_ptr<ZSTD_CCtx, decltype([](ZSTD_CCtx* c) { ZSTD_freeCCtx(c); })> context(ZSTD_createCCtx());
    ZSTD_CCtx_setParameter(context.get(), ZSTD_c_compressionLevel, zstd_level);
    ZSTD_CCtx_setParameter(context.get(), ZSTD_c_checksumFlag, 1);
    const size_t packed = ZSTD_compress2(context.get(), data.data() + kHeader, data.size() - kHeader, picture.levels.get(), picture.size);
    if (ZSTD_isError(packed)) { error = ZSTD_getErrorName(packed); return false; }
    std::FILE* file = std::fopen(path.c_str(), "wb");
    if (!file) { error = std::strerror(errno); return false; }
    const bool written = std::fwrite(data.data(), 1, kHeader + packed, file) == kHeader + packed;
    if (std::fclose(file) || !written) { error = "writing failed"; return false; }
    return true;
}

void decode_bc7_block(const std::byte* block, uint32_t (&rgba)[16]) {
    uint64_t low, high;
    std::memcpy(&low, block, 8);
    std::memcpy(&high, block + 8, 8);
    const auto take = [&](int bits) { // 0..8 bits
        const unsigned v = unsigned(low & ((1u << bits) - 1));
        if (bits) { low = low >> bits | high << (64 - bits); high >>= bits; }
        return v;
    };
    const int number = std::countr_zero(unsigned(low & 255) | 256u);
    if (number == 8) { std::fill_n(rgba, 16, 0u); return; } // reserved
    const Mode& m = kModes[number];
    take(number + 1);
    const unsigned partition = take(m.partition_bits), rotation = take(m.rotation_bits), selector = take(m.selector_bits);

    unsigned ends[6][4]; // two for each subset
    const int count = m.subsets * 2;
    for (int c = 0; c < 4; ++c)
        for (int e = 0; e < count; ++e) ends[e][c] = c < 3 ? take(m.color_bits) : m.alpha_bits ? take(m.alpha_bits) : 255;
    const int extra = m.own_p | m.shared_p;
    if (extra) {
        unsigned p[6];
        for (int e = 0; e < count; ++e) p[e] = m.shared_p && e % 2 ? p[e - 1] : take(1);
        for (int e = 0; e < count; ++e) for (int c = 0; c < (m.alpha_bits ? 4 : 3); ++c) ends[e][c] = ends[e][c] << 1 | p[e];
    }
    for (int e = 0; e < count; ++e)
        for (int c = 0; c < (m.alpha_bits ? 4 : 3); ++c) {
            const int bits = (c < 3 ? m.color_bits : m.alpha_bits) + extra;
            const unsigned v = ends[e][c] << (8 - bits);
            ends[e][c] = v | v >> bits;
        }

    uint8_t subset[16], first[16], second[16];
    for (unsigned i = 0; i < 16; ++i) {
        subset[i] = uint8_t(m.subsets == 1 ? 0 : m.subsets == 2 ? kTwo[partition] >> i & 1 : kThree[partition] >> 2 * i & 3);
        const bool anchor = i == 0 || (m.subsets == 2 && i == kAnchorOfTwo[partition]) ||
                            (m.subsets == 3 && (i == kAnchorsOfThree[0][partition] || i == kAnchorsOfThree[1][partition]));
        first[i] = uint8_t(take(m.index_bits - anchor));
    }
    if (m.second_index_bits) for (int i = 0; i < 16; ++i) second[i] = uint8_t(take(m.second_index_bits - (i == 0)));

    const uint8_t *color = first, *alpha = m.second_index_bits ? second : first;
    int color_bits = m.index_bits, alpha_bits = m.second_index_bits ? m.second_index_bits : m.index_bits;
    if (selector) { std::swap(color, alpha); std::swap(color_bits, alpha_bits); }
    for (int i = 0; i < 16; ++i) {
        const unsigned *a = ends[subset[i] * 2], *b = ends[subset[i] * 2 + 1], wc = kWeights[color_bits][color[i]], wa = kWeights[alpha_bits][alpha[i]];
        const auto mix = [&](int c, unsigned weight) { return ((64 - weight) * a[c] + weight * b[c] + 32) >> 6; };
        unsigned v[4] = {mix(0, wc), mix(1, wc), mix(2, wc), mix(3, wa)};
        if (rotation) std::swap(v[3], v[rotation - 1]);
        rgba[i] = v[0] | v[1] << 8 | v[2] << 16 | v[3] << 24;
    }
}

void decode_bc1_block(const std::byte* block, uint32_t (&rgba)[16]) {
    uint16_t ends[2];
    uint32_t indices;
    std::memcpy(ends, block, 4);
    std::memcpy(&indices, block + 4, 4);
    uint32_t colors[4];
    for (int i = 0; i < 2; ++i) {
        const uint32_t r = ends[i] >> 11, g = ends[i] >> 5 & 63, b = ends[i] & 31;
        colors[i] = (r << 3 | r >> 2) | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2) << 16 | 0xff000000u;
    }
    const auto mix = [&](uint32_t one, uint32_t two) {
        uint32_t out = 0xff000000u;
        for (int s = 0; s < 24; s += 8) out |= ((colors[0] >> s & 255) * one + (colors[1] >> s & 255) * two + (one + two) / 2) / (one + two) << s;
        return out;
    };
    colors[2] = ends[0] > ends[1] ? mix(2, 1) : mix(1, 1);
    colors[3] = ends[0] > ends[1] ? mix(1, 2) : 0xff000000u;
    for (int i = 0; i < 16; ++i) rgba[i] = colors[indices >> 2 * i & 3];
}

void leave_out_levels(BlockPicture& picture, int side) {
    while (picture.size && std::max(picture.width, picture.height) > side) {
        const size_t first = size_t((picture.width + 3) / 4) * size_t((picture.height + 3) / 4) * block_bytes(picture.format);
        picture.levels = {picture.levels, picture.levels.get() + first};
        picture.size -= first;
        picture.width = std::max(1, picture.width / 2);
        picture.height = std::max(1, picture.height / 2);
    }
}

Image decode_blocks(const BlockPicture& picture) {
    Image out;
    if (!picture.size) return out;
    out.width = picture.width; out.height = picture.height;
    out.rgba.resize(size_t(out.width) * size_t(out.height));
    const std::byte* block = picture.levels.get();
    uint32_t px[16];
    for (int y = 0; y < out.height; y += 4)
        for (int x = 0; x < out.width; x += 4, block += block_bytes(picture.format)) {
            picture.format == BlockFormat::Bc1 ? decode_bc1_block(block, px) : decode_bc7_block(block, px);
            for (uint32_t& p : px)
                if (const uint32_t a = p >> 24; a == 0) p = 0;
                else if (a < 255) {
                    const auto straight = [&](int shift) { return std::min(255u, ((p >> shift & 255) * 255 + a / 2) / a) << shift; };
                    p = straight(0) | straight(8) | straight(16) | a << 24;
                }
            const int w = std::min(4, out.width - x);
            for (int row = 0; row < std::min(4, out.height - y); ++row)
                std::copy_n(px + row * 4, w, out.rgba.data() + size_t(y + row) * size_t(out.width) + size_t(x));
        }
    return out;
}
} // namespace pc2::formats
