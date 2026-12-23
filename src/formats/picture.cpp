#include "formats/picture.h"
#include <algorithm>

namespace pc2::formats {
std::optional<Picture> decode_tga(Bytes file, std::string& error) {
    auto fail = [&](std::string_view what) { error = what; return std::nullopt; };
    Reader r(file);
    const auto id_size = r.read<uint8_t>(), has_map = r.read<uint8_t>(), type = r.read<uint8_t>();
    r.skip(2);
    const auto map_length = r.read<uint16_t>();
    const auto map_bits = r.read<uint8_t>();
    r.skip(4);
    Picture out;
    out.width = r.read<uint16_t>();
    out.height = r.read<uint16_t>();
    const auto depth = r.read<uint8_t>(), descriptor = r.read<uint8_t>();
    r.skip(id_size);
    const Bytes map = r.take(has_map ? size_t(map_length) * map_bits / 8 : 0);
    if (!r.ok()) return fail("TGA header is truncated");
    const int kind = type & 7;
    if ((type & ~8) != kind || kind < 1 || kind > 3) return fail("unsupported TGA type");
    out.bpp = depth == 15 ? 16 : depth;
    if (kind == 2 ? out.bpp != 16 && out.bpp != 24 && out.bpp != 32 : out.bpp != 8) return fail("unsupported TGA pixel depth");
    if (kind == 1 && (!has_map || map_bits != 24 || map.size() > 768)) return fail("unsupported TGA colour map");
    if (out.width == 0 || out.height == 0 || out.width > kMaxPixels / out.height) return fail("TGA dimensions are out of range");
    if (out.bpp == 8) {
        out.palette.resize(768);
        if (kind == 1) std::ranges::copy(map, out.palette.begin());
        else for (size_t i = 0; i < 768; ++i) out.palette[i] = uint8_t(i / 3);
    }

    const size_t pixel = size_t(out.bpp) / 8, row = size_t(out.width) * pixel, total = row * size_t(out.height);
    std::vector<uint8_t> packed; // only for RLE
    Bytes source;
    if (type & 8) {
        if (total / 128 > r.remaining()) return fail("TGA data is truncated");
        packed.reserve(total);
        while (packed.size() < total) {
            const auto head = r.read<uint8_t>();
            const size_t count = std::min((size_t(head) & 0x7f) + 1, (total - packed.size()) / pixel);
            const Bytes run = r.take(head & 0x80 ? pixel : count * pixel);
            if (!r.ok()) return fail("TGA data is truncated");
            for (size_t i = 0; i < (head & 0x80 ? count : 1); ++i) packed.insert(packed.end(), run.begin(), run.end());
        }
        source = packed;
    } else {
        source = r.take(total);
        if (!r.ok()) return fail("TGA data is truncated");
    }
    if (descriptor & 0x20) {
        if (!packed.empty()) out.data = std::move(packed);
        else out.data.assign(source.begin(), source.end());
    } else {
        out.data.resize(total);
        for (size_t y = 0; y < size_t(out.height); ++y) std::memcpy(&out.data[y * row], &source[total - (y + 1) * row], row);
    }
    return out;
}

std::optional<Picture> decode_pcx(Bytes file, std::string& error) {
    auto fail = [&](std::string_view what) { error = what; return std::nullopt; };
    Reader r(file);
    const auto magic = r.read<uint8_t>();
    r.skip(1);
    const auto rle = r.read<uint8_t>(), bits = r.read<uint8_t>();
    const auto x0 = r.read<uint16_t>(), y0 = r.read<uint16_t>(), x1 = r.read<uint16_t>(), y1 = r.read<uint16_t>();
    r.skip(53);
    const auto planes = r.read<uint8_t>();
    const size_t stride = r.read<uint16_t>();
    r.skip(60);
    if (!r.ok() || magic != 10 || x1 < x0 || y1 < y0) return fail("not a PCX picture");
    if (rle != 1 || bits != 8 || (planes != 1 && planes != 3)) return fail("unsupported PCX pixel format");
    Picture out;
    out.width = x1 - x0 + 1;
    out.height = y1 - y0 + 1;
    out.bpp = planes * 8;
    const size_t width = size_t(out.width), height = size_t(out.height), line = stride * planes;
    if (out.width > kMaxPixels / out.height || stride < width || line * height / 63 > r.remaining()) return fail("PCX dimensions are out of range");
    out.data.resize(width * height * planes);
    size_t at = 0;
    for (const size_t total = line * height; at < total;) {
        auto value = r.read<uint8_t>();
        size_t count = 1;
        if ((value & 0xc0) == 0xc0) { count = value & 0x3f; value = r.read<uint8_t>(); }
        if (!r.ok()) return fail("PCX data is truncated");
        for (; count && at < total; --count, ++at) {
            const size_t y = at / line, plane = at % line / stride, x = at % stride;
            if (x < width) out.data[(y * width + x) * planes + (planes - 1 - plane)] = value; // R,G,B planes become B,G,R
        }
    }
    if (planes == 1) {
        if (file.size() < 128 + 769 || file[file.size() - 769] != 12) return fail("PCX palette is missing");
        const Bytes rgb = file.last(768);
        out.palette.resize(768);
        for (size_t i = 0; i < 768; ++i) out.palette[i] = rgb[i / 3 * 3 + 2 - i % 3];
    }
    return out;
}
} // namespace pc2::formats
