#include "formats/png.h"
#include <bit>
#include <cerrno>
#include <cstdio>
#include <format>
#include <zlib.h>

namespace pc2::formats {
bool write_png(const std::filesystem::path& path, const Image& image, std::string& error) {
    if (image.width <= 0 || image.height <= 0) { error = "image is empty"; return false; }
    const size_t row = size_t(image.width) * 4, height = size_t(image.height);
    std::vector<uint8_t> raw((row + 1) * height); // filter byte 0 (none) in front of every row
    for (size_t y = 0; y < height; ++y) std::memcpy(&raw[y * (row + 1) + 1], &image.rgba[y * size_t(image.width)], row);
    uLongf packed_size = compressBound(raw.size());
    std::vector<uint8_t> packed(packed_size);
    if (compress2(packed.data(), &packed_size, raw.data(), raw.size(), 6) != Z_OK) { error = "compression failed"; return false; }
    packed.resize(packed_size);

    std::FILE* file = std::fopen(path.c_str(), "wb");
    if (!file) { error = std::format("{}: {}", path.string(), std::strerror(errno)); return false; }
    auto be32 = [](uint32_t v) { return std::byteswap(v); };
    auto chunk = [&](const char (&type)[5], const uint8_t* data, size_t size) {
        const uint32_t length = be32(uint32_t(size));
        uLong crc = crc32(0, reinterpret_cast<const Bytef*>(type), 4);
        if (size) crc = crc32(crc, data, uInt(size));
        const uint32_t check = be32(uint32_t(crc));
        std::fwrite(&length, 4, 1, file);
        std::fwrite(type, 4, 1, file);
        if (size) std::fwrite(data, 1, size, file);
        std::fwrite(&check, 4, 1, file);
    };
    std::fwrite("\x89PNG\r\n\x1a\n", 1, 8, file);
    uint8_t header[13] = {0, 0, 0, 0, 0, 0, 0, 0, 8, 6, 0, 0, 0};
    const uint32_t w = be32(uint32_t(image.width)), h = be32(uint32_t(image.height));
    std::memcpy(header, &w, 4);
    std::memcpy(header + 4, &h, 4);
    chunk("IHDR", header, sizeof header);
    chunk("IDAT", packed.data(), packed.size());
    chunk("IEND", nullptr, 0);
    const bool ok = !std::ferror(file);
    if (std::fclose(file) != 0 || !ok) { error = std::format("{}: {}", path.string(), std::strerror(errno)); return false; }
    return true;
}
} // namespace pc2::formats
