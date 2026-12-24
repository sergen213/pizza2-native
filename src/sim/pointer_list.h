#pragma once
#include <algorithm>
#include "sim/host.h"
#include "sim/object.h"

namespace pc2::sim {
// The original's growing array of pointers.
template <class T> struct PointerList {
    static constexpr int32_t kFirstRoom = 60, kMoreRoom = 20;
    Ptr<Ptr<T>> items;
    int32_t count, room;

    void create() {
        items = allocate(kFirstRoom);
        room = kFirstRoom;
        count = 0;
    }
    void destroy() { host().release(items.get()); }     // the fields keep their values
    void clear() { count = 0; }
    T* at(int32_t i) const { return i >= 0 && i < count ? items[i].get() : nullptr; }
    void add(T* item) {
        if (count >= room) {
            Ptr<T>* const more = allocate(room + kMoreRoom);
            std::copy_n(items.get(), count, more);
            host().release(items.get());
            items = more;
            room += kMoreRoom;
        }
        items[count++] = item;
    }
private:
    static Ptr<T>* allocate(int32_t n) { return static_cast<Ptr<T>*>(host().allocate(uint32_t(n) * sizeof(Ptr<T>))); }
};
static_assert(sizeof(PointerList<int>) == 0xc);
} // namespace pc2::sim
