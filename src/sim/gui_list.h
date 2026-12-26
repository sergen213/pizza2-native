#pragma once
#include "sim/object.h"

namespace pc2::sim::gui {
// The window system's own growing array of numbers or pointers. One lock for all of them.
struct NumberList {
    static constexpr int32_t kMoreRoom = 20;
    uint32_t vtable;
    Ptr<uint32_t> items;
    int32_t count, room;
    int32_t entries;                            // always equal to count

    void create();
    void destroy();                             // the fields keep their values
    void clear();                               // also gives the memory back
    int32_t add(uint32_t item);                 // returns its position
    int32_t add(const void* item) { return add(address_of(item)); }
    bool remove_at(int32_t position);
    bool remove(uint32_t item);
    uint32_t at(int32_t position) const { return position >= 0 && position < shared(count) ? from_address<const uint32_t>(shared(items.value))[position] : 0; }
    int32_t position_of(uint32_t item) const;   // -1 when absent
};
static_assert(sizeof(NumberList) == 0x14);
} // namespace pc2::sim::gui
