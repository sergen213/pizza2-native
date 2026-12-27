#pragma once
#include "sim/object.h"

namespace pc2::sim {
// The colours of 8-bit pictures.
struct Palette {
    static constexpr int32_t kColours = 256, kFileBytes = 3 * kColours;
    Ptr<uint8_t> file;                              // blue, green, red; null when they were only needed for the table
    uint16_t colours[kColours];
    uint16_t unused_204;                            // no code touches it
    int16_t shared;                                 // kOwn: belongs to one sprite; every palette of the shipped files does
    uint8_t six_green_bits;                         // false for sprites with coverage levels, which mix colours of 5 bits
    uint8_t padding_209[3];
    static constexpr int16_t kOwn = -1;

    void create(bool six_bits, const uint8_t* from, bool drop_file);
    void convert(bool six_bits, const uint8_t* from);
    void recolour(bool six_bits, int32_t variant);  // the table, from the colours of the file; 0 to 7, of which 6 changes nothing
    void destroy();
};
static_assert(sizeof(Palette) == 0x20c);
Palette* new_palette(bool six_bits, const uint8_t* from, bool drop_file);
void delete_palette(Palette*);                      // null is allowed

// Palettes that several sprites share.
struct PaletteSet {
    Ptr<Ptr<Palette>> palettes;
    Ptr<uint8_t> file;
    int32_t count;
    Palette* at(int32_t index) { return index >= 0 && index < count ? palettes[index].get() : nullptr; }
    int32_t find(const Palette&);                   // the same colours; -1 = none
    void destroy();
};
static_assert(sizeof(PaletteSet) == 12);
} // namespace pc2::sim
