// Pictures that are drawn without gaps. They are read from TGA and PCX files.
#include "sim/picture.h"
#include <algorithm>
#include <cstring>
#include <vector>
#include "sim/archive_file.h"
#include "sim/drawing_ports.h"
#include "sim/host.h"
#include "sim/stream.h"
#include "sim/surface.h"

namespace pc2::sim {
namespace {
struct __attribute__((packed)) TgaHeader {
    uint8_t text_bytes, has_palette, type;
    uint16_t first_colour, colours;
    uint8_t colour_bits;
    int16_t x, y, width, height;
    uint8_t bits, order;
    static constexpr uint8_t kPalette = 1, kColours = 2, kRuns = 8;                     // type
    static constexpr uint8_t kFromTop = 0x20;                                           // order
};
static_assert(sizeof(TgaHeader) == 18);
struct __attribute__((packed)) PcxHeader {
    uint8_t maker, version, runs, bits;
    int16_t left, top, right, bottom;
    uint8_t unused[53], planes;
    uint16_t line_bytes;
    uint8_t reserved[60];
};
static_assert(sizeof(PcxHeader) == 128);

void upper_case(char* to, const char* from) {
    do *to++ = *from >= 'a' && *from <= 'z' ? char(*from - 'a' + 'A') : *from; while (*from++);
}
} // namespace

// ---- life ------------------------------------------------------------------------------------------------------
void Picture::allocate() {
    data_bytes() = bytes_per_pixel() * width() * height();
    data() = static_cast<uint8_t*>(host().allocate(uint32_t((data_bytes() >> 1) * 2 + 2)));
}
void Picture::create(int32_t new_width, int32_t new_height, int32_t kind) {
    palette() = nullptr;
    const int32_t bytes = kind < 8 ? kind : kind < 16 ? 1 : kind <= 24 ? 2 : kind <= 32 ? 3 : 4; // as the original has it: 24 bits get two bytes
    if (bytes == 1) {
        constexpr uint8_t kBlack[Palette::kFileBytes]{};
        palette() = new_palette(false, kBlack, false);
    }
    bytes_per_pixel() = uint8_t(bytes);
    bits_per_pixel() = uint8_t(bytes << 3);
    width() = new_width;
    height() = new_height;
    allocate();
}
bool Picture::create(Surface& s, Archives& a, const char* file) {
    data() = nullptr;
    palette() = nullptr;
    char upper[kNameBytes];
    upper_case(upper, file);
    const bool tga = std::strstr(upper, ".TGA"), pcx = std::strstr(upper, ".PCX");
    if (!tga && !pcx) return false;
    std::strcpy(name(), upper);
    if (!(tga ? read_tga(s, a) : read_pcx(s, a))) return false;
    if (bytes_per_pixel() == 2 && s.six_green_bits()) convert_from_555(reinterpret_cast<uint16_t*>(data().get()), width() * height());
    return true;
}
void Picture::destroy() {
    host().release(data().get());
    delete_palette(palette().get());
}

Picture* new_picture(int32_t width, int32_t height, int32_t kind) {
    auto* const p = static_cast<Picture*>(host().allocate(Picture::kBytes));
    p->vtable() = host().vtable(Class::Picture);
    p->create(width, height, kind);
    return p;
}
Picture* new_picture(Surface& display, Archives& archives, const char* file) {
    auto* const p = static_cast<Picture*>(host().allocate(Picture::kBytes));
    p->vtable() = host().vtable(Class::Picture);
    if (p->create(display, archives, file)) return p;
    delete_picture(p);
    return nullptr;
}
void delete_picture(Picture* p) {
    if (!p) return;
    drawing_ports().destroy(*p);
    host().release(p);
}

// ---- files -----------------------------------------------------------------------------------------------------
bool Picture::read_tga(Surface& s, Archives& a) {
    ArchiveFile f(a, name());
    if (!f) return false;
    const auto header = f.get<TgaHeader>();
    f.skip(header.text_bytes);
    width() = header.width;
    height() = header.height;
    bits_per_pixel() = header.bits;
    bytes_per_pixel() = header.bits < 9 ? 1 : header.bits < 17 ? 2 : header.bits < 25 ? 3 : 4;
    if (header.has_palette) {
        uint8_t colours[Palette::kFileBytes]{};
        f.read(colours, uint32_t(header.colours * header.colour_bits >> 3));
        palette() = new_palette(s.six_green_bits(), colours, false);
    }
    allocate();
    const int32_t line_bytes = width() * bytes_per_pixel();
    const auto stored = [&](int32_t i) { return line(header.order & TgaHeader::kFromTop ? i : height() - 1 - i); };
    if (!(header.type & TgaHeader::kRuns)) {
        for (int32_t i = 0; i < height(); ++i) f.read(stored(i), uint32_t(line_bytes));
        return true;
    }
    // Runs may go on in the next line.
    std::vector<uint8_t> packed(f.bytes());
    f.read(packed.data(), f.bytes());
    const uint8_t* from = packed.data();
    const int32_t pixel = bytes_per_pixel();
    int32_t i = 0, x = 0;
    for (uint8_t* to = stored(0); i < height();) {
        const uint8_t control = *from++;
        const bool repeats = control & 0x80;
        for (int32_t left = (control & 0x7f) + 1; left > 0 && i < height();) {
            const int32_t count = std::min(left, (line_bytes - x) / pixel);
            if (repeats) for (int32_t k = 0; k < count; ++k) std::memcpy(to + x + k * pixel, from, size_t(pixel));
            else { std::memcpy(to + x, from, size_t(count * pixel)); from += count * pixel; }
            left -= count;
            x += count * pixel;
            if (x == line_bytes) { x = 0; if (++i < height()) to = stored(i); }
        }
        if (repeats) from += pixel;
    }
    return true;
}
bool Picture::read_pcx(Surface& s, Archives& a) {
    ArchiveFile f(a, name());
    if (!f) return false;
    const auto header = f.get<PcxHeader>();
    if (header.planes != 1 || header.bits != 8) return false;
    width() = header.right - header.left + 1;
    height() = header.bottom - header.top + 1;
    bits_per_pixel() = 8;
    bytes_per_pixel() = 1;
    allocate();
    std::vector<uint8_t> packed(f.bytes());
    f.read(packed.data(), f.bytes());
    const uint8_t* from = packed.data();
    constexpr uint8_t kRun = 0xc0;                  // the lower bits are the length then
    for (int32_t y = 0; y < height(); ++y)
        for (int32_t x = 0; x < header.line_bytes;) {
            const uint8_t first = *from++;
            const int32_t count = (first & kRun) == kRun ? first & ~kRun : 1;
            const uint8_t colour = (first & kRun) == kRun ? *from++ : first;
            for (int32_t k = 0; k < count; ++k, ++x) if (x < width()) line(y)[x] = colour;
        }
    ++from;                                         // the mark before the palette
    uint8_t colours[Palette::kFileBytes];
    for (int32_t i = 0; i < Palette::kFileBytes; i += 3) { colours[i] = from[i + 2]; colours[i + 1] = from[i + 1]; colours[i + 2] = from[i]; }
    palette() = new_palette(s.six_green_bits(), colours, false);
    return true;
}

void Picture::write_tga(Writer& w, bool runs) {
    const bool has_colours = bits_per_pixel() == 8;
    TgaHeader header{};
    header.has_palette = has_colours;
    header.type = uint8_t((has_colours ? TgaHeader::kPalette : TgaHeader::kColours) | (runs ? TgaHeader::kRuns : 0));
    header.colours = has_colours ? Palette::kColours : 0;
    header.colour_bits = has_colours ? 24 : 0;
    header.width = int16_t(width());
    header.height = int16_t(height());
    header.bits = bits_per_pixel();
    header.order = TgaHeader::kFromTop;
    w.put(header);
    if (has_colours) w.write(palette()->file.get(), Palette::kFileBytes);

    const size_t bytes = has_colours ? 1 : 2, count = size_t(width());
    std::vector<uint16_t> pixels(count);
    std::vector<uint8_t> packed;
    const auto put = [&](size_t i) { for (size_t b = 0; b < bytes; ++b) packed.push_back(uint8_t(pixels[i] >> 8 * b)); };
    const auto three_equal = [&](size_t i) { return i + 2 < count && pixels[i] == pixels[i + 1] && pixels[i] == pixels[i + 2]; };
    constexpr size_t kLongest = 128;
    for (size_t y = 0; y < size_t(height()); ++y) {
        for (size_t x = 0; x < count; ++x)
            pixels[x] = has_colours ? data()[y * count + x] : to_555(reinterpret_cast<const uint16_t*>(data().get())[y * count + x]);
        packed.clear();
        for (size_t x = 0; x < count;) {
            size_t end = x + 1;
            if (!runs) put(x);
            else if (three_equal(x)) {
                while (end < count && end < x + kLongest && pixels[end] == pixels[x]) ++end;
                packed.push_back(uint8_t((end - x - 1) | 0x80));
                put(x);
            } else {
                while (end < count && end < x + kLongest && !three_equal(end)) ++end;
                packed.push_back(uint8_t(end - x - 1));
                for (size_t i = x; i < end; ++i) put(i);
            }
            x = end;
        }
        w.write(packed.data(), uint32_t(packed.size()));
    }
}

// ---- pixels ----------------------------------------------------------------------------------------------------
void Picture::convert_to_16_bits() {
    if (bits_per_pixel() == 16) return;
    const int32_t count = width() * height();
    auto* const to = static_cast<uint16_t*>(host().allocate(uint32_t(count) * sizeof(uint16_t)));
    for (int32_t i = 0; i < count; ++i) to[i] = palette()->colours[data()[i]];
    host().release(data().get());
    data() = reinterpret_cast<uint8_t*>(to);
    bits_per_pixel() = 16;
    data_bytes() = count * int32_t(sizeof(uint16_t));
}
void Picture::clear() { std::memset(data().get(), 0, size_t(bits_per_pixel() >> 3) * size_t(width()) * size_t(height())); }
void Picture::aim(Surface& s) { s.aim_at(reinterpret_cast<uint16_t*>(data().get()), uint16_t(width()), uint16_t(height()), width() * 2, false); }

void Picture::draw(Surface& s, int32_t x, int32_t y, int32_t shown_width, int32_t shown_height, int32_t from_x, int32_t from_y) {
    drawing_ports().draw(*this, s, x, y, shown_width, shown_height, from_x, from_y);
}
void Picture::draw_pixels(Surface& s, int32_t x, int32_t y, int32_t shown_width, int32_t shown_height, int32_t from_x, int32_t from_y) {
    if (from_x < 0) { x -= from_x; from_x = 0; }
    if (from_y < 0) { y -= from_y; from_y = 0; }
    if (shown_width < 0) {
        shown_width = width() - from_x;
        shown_height = height() - from_y;
    } else {
        shown_width = std::min(shown_width, width() - from_x);
        shown_height = std::min(shown_height, height() - from_y);
    }
    if (x < s.clip_left()) { from_x = s.clip_left() - x; shown_width -= from_x; x = s.clip_left(); }
    if (y < s.clip_top()) { from_y = s.clip_top() - y; shown_height -= from_y; y = s.clip_top(); }
    shown_width = std::min(shown_width, s.clip_right() - x);
    shown_height = std::min(shown_height, s.clip_bottom() - y);
    if (shown_width <= 0) return;
    uint16_t* to = s.pixels().get() + y * s.row() + x;
    const int32_t first = from_y * width() + from_x;
    if (bits_per_pixel() == 8) {
        const uint16_t* const colours = palette()->colours;
        const uint8_t* from = data().get() + first;
        for (; shown_height > 0; --shown_height, to += s.row(), from += width())
            for (int32_t i = 0; i < shown_width; ++i) to[i] = colours[from[i]];
    } else if (bits_per_pixel() <= 16) {
        const auto* from = reinterpret_cast<const uint16_t*>(data().get()) + first;
        for (; shown_height > 0; --shown_height, to += s.row(), from += width()) std::memcpy(to, from, size_t(shown_width) * sizeof *to);
    }
}
bool Picture::capture(Surface& s, int32_t x, int32_t y) { return drawing_ports().capture(*this, s, x, y); }
bool Picture::capture_pixels(Surface& s, int32_t x, int32_t y) {
    if (bits_per_pixel() != 15 && bits_per_pixel() != 16) return false;
    const int32_t first = std::max(-y, 0), last = std::min(height(), s.height() - y);
    if (last <= first) return false;
    if (last - first < height()) std::memset(data().get(), 0, size_t(width()) * size_t(height())); // only the upper half, as in the original
    // Not limited on the right: what lies there belongs to the next row. On the left the original writes behind the end of the picture.
    const int32_t hidden = std::max(-x, 0), count = width() - hidden;
    if (count <= 0) return true;
    auto* const to = reinterpret_cast<uint16_t*>(data().get());
    for (int32_t row = first; row < last; ++row)
        std::memcpy(to + row * width() + hidden, s.pixels().get() + (y + row) * s.row() + x + hidden, size_t(count) * sizeof *to);
    return true;
}
} // namespace pc2::sim
