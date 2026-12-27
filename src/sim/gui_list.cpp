// Lists of numbers and of pointers, as the window system keeps them.
#include "sim/gui_list.h"
#include <algorithm>
#include <cstring>
#include "sim/gui_ports.h"
#include "sim/host.h"
#include "sim/lock.h"

namespace pc2::sim::gui {
void NumberList::create() {
    vtable = ports().list_vtable();
    items = {};
    count = room = entries = 0;
}
void NumberList::destroy() {
    vtable = ports().list_vtable();
    if (items) host().release(items.get());
}
void NumberList::clear() {
    if (items) host().release(items.get());
    items = {};
    count = room = entries = 0;
}
int32_t NumberList::add(uint32_t item) {
    const Locked lock(ports().lists_lock());
    if (count >= room) {
        auto* const more = static_cast<uint32_t*>(host().allocate(uint32_t(room + kMoreRoom) * 4));
        if (items) {
            std::copy_n(items.get(), room, more);
            host().release_later(items.get());
        }
        shared(items.value) = address_of(more);
        room += kMoreRoom;
    }
    items[count] = item;
    shared(count) = count + 1;
    ++entries;
    return count - 1;
}
bool NumberList::remove_at(int32_t position) {
    if (position < 0 || position >= room) return false;     // not: >= count
    const Locked lock(ports().lists_lock());
    --count;
    --entries;
    std::memmove(&items[position], &items[position + 1], size_t(room - position - 1) * 4);
    return true;
}
bool NumberList::remove(uint32_t item) {
    const Locked lock(ports().lists_lock());
    const int32_t position = position_of(item);
    if (position < 0) return false;
    remove_at(position);
    return true;
}
int32_t NumberList::position_of(uint32_t item) const {
    for (int32_t i = 0; i < count; ++i) if (items[i] == item) return i;
    return -1;
}
} // namespace pc2::sim::gui
