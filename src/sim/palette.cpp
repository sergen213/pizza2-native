// The colours of 8-bit pictures.
#include "sim/palette.h"
#include <cstring>
#include "sim/host.h"
#include "sim/surface.h"

namespace pc2::sim {
void Palette::convert(bool six_bits, const uint8_t* from) {
    six_green_bits = six_bits;
    for (int32_t i = 0; i < kColours; ++i) {
        const uint8_t* const c = from + 3 * i;
        const uint16_t colour = to_16_bits(c[2], c[1], c[0]);
        colours[i] = six_bits ? colour : uint16_t((colour & 0xffc0) >> 1 | (colour & 0x1f));
    }
}
void Palette::create(bool six_bits, const uint8_t* from, bool drop_file) {
    shared = kOwn;
    file = nullptr;
    if (!drop_file) {
        file = static_cast<uint8_t*>(host().allocate(kFileBytes));
        std::memcpy(file.get(), from, kFileBytes);
    }
    convert(six_bits, from);
}
// Lights in the windows of a city and the like: the colours of the picture change places.
void Palette::recolour(bool six_bits, int32_t variant) {
    for (int32_t i = 0; i < kColours; ++i) {
        const uint8_t blue = file[3 * i], green = file[3 * i + 1], red = file[3 * i + 2];
        const auto middle = uint8_t((red + green) / 2);
        struct { uint8_t red, green, blue; } c{red, green, blue};
        switch (variant) {
        case 0: c = {red, blue, blue}; break;
        case 1: c = {red, red, blue}; break;
        case 2: c = {green, green, red}; break;
        case 3: c = {blue, red, green}; break;
        case 4: c = {middle, green, middle}; break;
        case 5: c = {blue, red, red}; break;
        case 7: c = {blue, middle, middle}; break;
        default: break;
        }
        const uint16_t colour = to_16_bits(c.red, c.green, c.blue);
        colours[i] = six_bits ? colour : uint16_t((colour & 0xffc0) >> 1 | (colour & 0x1f));
    }
}
void Palette::destroy() { host().release(file.get()); }
Palette* new_palette(bool six_bits, const uint8_t* from, bool drop_file) {
    auto* const p = static_cast<Palette*>(host().allocate(sizeof(Palette)));
    p->create(six_bits, from, drop_file);
    return p;
}
void delete_palette(Palette* p) {
    if (!p) return;
    p->destroy();
    host().release(p);
}

int32_t PaletteSet::find(const Palette& p) {
    for (int32_t i = 0; i < count; ++i) if (!std::memcmp(p.file.get(), palettes[i]->file.get(), Palette::kFileBytes)) return i;
    return -1;
}
void PaletteSet::destroy() {
    if (palettes) {
        for (int32_t i = 0; i < count; ++i) delete_palette(palettes[i].get());
        host().release(palettes.get());
    }
    host().release(file.get());
}
} // namespace pc2::sim
