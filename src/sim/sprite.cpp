// Pictures with gaps: drawing, shadows and conversion.
#include "sim/sprite.h"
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
DrawingPorts* g_drawing_ports = nullptr;

// The beginning of a sprite's file. The pixels follow, and then the palette of 8-bit sprites.
struct __attribute__((packed)) FileHeader {
    int32_t data_bytes;
    uint8_t bits;
    uint8_t image[28];                              // Image from flags() to key()
};
static_assert(sizeof(FileHeader) == 0x21);
constexpr int32_t kLargest = 0x40000000;
} // namespace
void set_drawing_ports(DrawingPorts& p) { g_drawing_ports = &p; }
DrawingPorts& drawing_ports() { return *g_drawing_ports; }

void Sprite::create(int32_t new_width, int32_t new_height, int32_t new_key, int32_t bits, uint8_t new_flags) {
    const int32_t bytes = bits >> 3;
    flags() = new_flags;
    bits_per_pixel() = uint8_t(bits);
    row_bytes() = int16_t(bytes * new_width);
    canvas_width() = uint16_t(row_bytes());
    canvas_height() = uint16_t(new_height);
    rows() = int16_t(new_height);
    left() = top() = source_x() = source_y() = 0;
    data_bytes() = (new_width * new_height + (new_width & 1)) * bytes;
    key() = new_key;
    palette() = nullptr;
    palettes() = nullptr;
    colours() = nullptr;
    palette_count() = 1;
    turned_copy() = nullptr;
    turn() = kNotTurned;
    loads_late() = 0;
    loaded() = 1;
    file() = nullptr;
    data() = static_cast<uint8_t*>(host().allocate(uint32_t(data_bytes())));
}
Sprite::Error Sprite::create(Surface& surface, Archives& a, const char* name, bool late, bool drop_file_palette) {
    loads_late() = 0;
    loaded() = 1;
    file() = nullptr;
    turn() = kNotTurned;
    data() = turned_copy() = nullptr;
    palette() = nullptr;
    palettes() = nullptr;
    colours() = nullptr;
    palette_count() = 0;
    ArchiveFile f(a, name);
    if (!*name || !f) return Error::NoFile;
    FileHeader header;
    f.read(&header, sizeof header);
    std::memcpy(&flags(), header.image, sizeof header.image);
    palette_count() = 1;
    const int32_t palette_bytes = bits_per_pixel() == 8 ? Palette::kFileBytes : 0;
    if (header.data_bytes < 0 || header.data_bytes > kLargest - palette_bytes) return Error::Damaged;

    uint8_t file_palette[Palette::kFileBytes];
    const uint8_t* from = file_palette;
    if (late) {
        loads_late() = 1;
        loaded() = 0;
        file() = static_cast<char*>(host().allocate(uint32_t(std::strlen(name)) + 1));
        std::strcpy(file().get(), name);
        file_offset() = sizeof header;
        file_bytes() = header.data_bytes;
        archives() = &a;
        if (palette_bytes) {
            f.seek(uint32_t(header.data_bytes) + sizeof header);
            f.read(file_palette, sizeof file_palette);
        }
    } else {
        data() = static_cast<uint8_t*>(host().allocate(uint32_t(header.data_bytes + palette_bytes)));
        f.read(data().get(), uint32_t(header.data_bytes + palette_bytes));
        from = data().get() + header.data_bytes;
    }
    if (palette_bytes) {
        palette() = new_palette(surface.six_green_bits() && !(flags() & kCoverage), from, drop_file_palette);
        palette_in_use() = 0;
        colours() = palette()->colours;
    }
    if (!late && !(flags() & kCoverage)) convert_colours();
    return Error::None;
}
void Sprite::destroy() {
    if (palette() && palette()->shared == Palette::kOwn) delete_palette(palette().get());
    host().release(data().get());
    host().release(turned_copy().get());
    host().release(file().get());
    host().release(palettes().get());
}
void Sprite::load() {
    if (shared(loaded()) || !loads_late()) return;
    const Locked lock(drawing_ports().sprite_lock());
    if (loaded()) return;
    data() = static_cast<uint8_t*>(host().allocate(uint32_t(file_bytes())));
    if (ArchiveFile f(*archives(), file().get()); f) {
        f.seek(uint32_t(file_offset()));
        f.read(data().get(), uint32_t(file_bytes()));
    }
    if (!(flags() & kCoverage)) convert_colours();
    shared(loaded()) = 1;
}
void Sprite::convert_colours() {
    if (bits_per_pixel() != 15 && bits_per_pixel() != 16) return;
    auto* const colour = reinterpret_cast<uint16_t*>(data().get());
    const int32_t count = data_bytes() >> 1;
    if (flags() & kRuns) {
        for (int32_t i = 0; i < count; ++i) {
            const bool run = colour[i] == key();
            convert_from_555(colour + i, 1);
            if (run) ++i;                           // the length of a run
        }
    } else convert_from_555(colour, count);
    key() = from_555(uint32_t(key()));
}
void Sprite::write(Writer& w) {
    load();
    const bool converts = is_wide() && !(flags() & kCoverage);
    FileHeader header;
    header.data_bytes = data_bytes();
    header.bits = bits_per_pixel();
    std::memcpy(header.image, &flags(), sizeof header.image);
    if (is_wide()) {
        const int32_t file_key = to_555(uint32_t(key()));
        std::memcpy(header.image + sizeof header.image - sizeof file_key, &file_key, sizeof file_key);
    }
    w.write(&header, sizeof header);
    if (converts) {
        const auto* const from = reinterpret_cast<const uint16_t*>(data().get());
        std::vector<uint16_t> colours(size_t(data_bytes()) / 2);
        for (size_t i = 0; i < colours.size(); ++i) {
            colours[i] = to_555(from[i]);
            if (flags() & kRuns && from[i] == key() && i + 1 < colours.size()) { ++i; colours[i] = from[i]; } // the length of a run
        }
        w.write(colours.data(), uint32_t(data_bytes()));
    } else w.write(data().get(), uint32_t(data_bytes()));
    if (palette()) w.write(palette()->file.get(), Palette::kFileBytes);
}
void Sprite::aim(Surface& s) { s.aim_at(wide_pixels(), uint16_t(row_bytes() >> 1), uint16_t(rows()), row_bytes(), false); }
void Sprite::fill(int32_t colour) { drawing_ports().fill(*this, colour); }
void Sprite::fill_pixels(int32_t colour) {
    load();
    if (colour == kInvisible) {
        if (!flags()) set_key(0x3e0);               // a green that no file can have
        colour = key();
    }
    std::fill_n(reinterpret_cast<uint16_t*>(data().get()), data_bytes() >> 1, uint16_t(colour));
}

// ---- turning ---------------------------------------------------------------------------------------------------
namespace {
// Writes every pixel to the place that its row and column in the original picture get.
template <class Pixel, class Place> void turn_pixels(const uint8_t* from, uint8_t* to, int32_t width, int32_t height, Place&& place) {
    const auto* source = reinterpret_cast<const Pixel*>(from);
    auto* const turned = reinterpret_cast<Pixel*>(to);
    for (int32_t y = 0; y < height; ++y) for (int32_t x = 0; x < width; ++x) turned[place(x, y)] = *source++;
}
template <class Pixel> void turn_pixels(const uint8_t* from, uint8_t* to, int32_t w, int32_t h, int32_t how) {
    const auto turned = [&](auto place) { turn_pixels<Pixel>(from, to, w, h, place); };
    switch (how) {
    case 1: return turned([=](int32_t x, int32_t y) { return y * w + w - 1 - x; });
    case 2: return turned([=](int32_t x, int32_t y) { return x * h + h - 1 - y; });
    case 3: return turned([=](int32_t x, int32_t y) { return (w - 1 - x) * h + h - 1 - y; });
    case 4: return turned([=](int32_t x, int32_t y) { return (h - 1 - y) * w + w - 1 - x; });
    case 5: return turned([=](int32_t x, int32_t y) { return (h - 1 - y) * w + x; });
    case 6: return turned([=](int32_t x, int32_t y) { return (w - 1 - x) * h + y; });
    case 7: return turned([=](int32_t x, int32_t y) { return x * h + y; });
    default: return;
    }
}
} // namespace
void Sprite::turn_to(int32_t how) { drawing_ports().turn_to(*this, how); }
void Sprite::make_turned_copy(int32_t how) {
    if (turn() == how) return;
    how &= 7;
    turn() = uint8_t(how);
    load();
    if (flags() & kRuns || bits_per_pixel() != 8) return;
    if (!turned_copy()) turned_copy() = static_cast<uint8_t*>(host().allocate(uint32_t(data_bytes())));
    if (how == 0) std::memcpy(turned_copy().get(), data().get(), size_t(data_bytes()));
    else if (flags() & kCoverage) turn_pixels<uint16_t>(data().get(), turned_copy().get(), row_bytes(), rows(), how); // coverage and colour
    else turn_pixels<uint8_t>(data().get(), turned_copy().get(), row_bytes(), rows(), how);
    sides_exchanged() = how == 2 || how == 3 || how == 6 || how == 7;
}
void Sprite::draw_checkered() { drawing_ports().draw_checkered(*this); }
bool Sprite::hide_every_second_pixel() {
    if (flags() & kRuns || bits_per_pixel() != 8) return false;
    if (turn() == kNotTurned) turn_to(0);
    const Size size = lies_on_its_side() ? Size{rows(), row_bytes()} : Size{row_bytes(), rows()};
    const int32_t units = flags() & kCoverage ? 2 : 1;
    for (int32_t y = 0; y < size.height; ++y) {
        uint8_t* const line = turned_copy().get() + y * size.width * units;
        for (int32_t x = y & 1; x < size.width; x += 2) {
            if (units == 1) { line[x] = uint8_t(key()); continue; }
            line[2 * x] = 0;                        // a run of one
            line[2 * x + 1] = 1;
        }
    }
    return true;
}

// ---- drawing ---------------------------------------------------------------------------------------------------
void Sprite::draw(Surface& s, int32_t x, int32_t y) {
    load();
    const uint8_t* const from = turned_copy() ? turned_copy().get() : data().get();
    const bool on_side = lies_on_its_side();
    drawing_ports().draw(*this, s, from, colours().get(), x, y, on_side ? rows() : row_bytes(), on_side ? row_bytes() : rows());
}
void Sprite::draw_in_view(Surface& s, ChangedArea& changed, int32_t x, int32_t y, int32_t light) {
    load();
    if (light == kDaylight) light = drawing_ports().daylight();
    drawing_ports().draw_in_view(*this, s, changed, data().get(), colours().get(), x, y, uint8_t(light));
}
void Sprite::light_up(Surface& s, ChangedArea& changed, int32_t x, int32_t y) {
    load();
    light_up(s, changed, data().get(), x, y);
}
void Sprite::cast_shadow(Surface& s, int32_t x, int32_t y) { drawing_ports().draw_figure(*this, s, data().get(), nullptr, x, y, Figure::Shadow, 0); }

bool Sprite::lies_on(int32_t x, int32_t y, const uint8_t* mask) {
    constexpr int32_t kMaskWidth = 800, kMaskHeight = 600;
    load();
    x -= position().x;
    y -= position().y;
    if (bits_per_pixel() != 8 || !(flags() & kCoverage)) return false;
    const uint8_t* from = turned_copy() ? turned_copy().get() : data().get();
    const Size size = lies_on_its_side() ? Size{rows(), row_bytes()} : Size{row_bytes(), rows()};
    if (x < 0 || y < 0 || x + size.width > kMaskWidth || y + size.height > kMaskHeight) return false;
    mask += y * kMaskWidth + x;
    for (int32_t row = 0; row < size.height; ++row, mask += kMaskWidth)
        for (int32_t column = 0; column < size.width; from += 2) {
            if (!from[0]) column += flags() & kRuns ? from[1] : 1;
            else if (mask[column] == 0 || mask[column] == 0xff) return false;
            else ++column;
        }
    return true;
}

// ---- on the heap -----------------------------------------------------------------------------------------------
namespace {
Sprite* allocate_sprite() {
    auto* const s = static_cast<Sprite*>(host().allocate(Sprite::kBytes));
    s->vtable() = host().vtable(Class::Sprite);
    return s;
}
} // namespace
Sprite* load_sprite(Surface& display, Archives& archives, const char* file, bool& found) {
    Sprite* const s = allocate_sprite();
    found = s->create(display, archives, file, false, false) == Sprite::Error::None;
    return s;
}
Sprite* new_sprite(Surface& display, Archives& archives, const char* file) {
    bool found;
    Sprite* const s = load_sprite(display, archives, file, found);
    if (found) return s;
    delete_sprite(s);
    return nullptr;
}
Sprite* new_sprite(int32_t width, int32_t height, int32_t key, uint8_t flags) {
    Sprite* const s = allocate_sprite();
    s->create(width, height, key, 16, flags);
    return s;
}
void delete_sprite(Sprite* s) {
    if (!s) return;
    drawing_ports().destroy(*s);
    s->vtable() = host().vtable(Class::SpriteBase);     // what the original leaves behind, too
    host().release(s);
}
} // namespace pc2::sim
