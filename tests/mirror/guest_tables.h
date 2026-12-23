#pragma once
// The two tables of the original executable that the replay reads at their fixed guest addresses.
#include <sys/mman.h>
#include <cstdint>
#include "mirror/internal.h"

inline bool map_guest_tables() {
    static const bool ok = [] {
        const auto map = [](uintptr_t at) {
            return mmap(reinterpret_cast<void*>(at & ~uintptr_t(0xfff)), 0x4000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) != MAP_FAILED;
        };
        if (!map(0x584518) || !map(0x574798)) return false; // dither stays 0
        int* blend = reinterpret_cast<int*>(uintptr_t(0x584518));
        for (int row = 0; row < 16; ++row)
            for (int d = -31; d < 32; ++d) blend[row * 64 + d + 31] = int(double(row) * d * (1 / 15.0));
        pc2::mirror::set_blend_table(blend);
        return true;
    }();
    return ok;
}
