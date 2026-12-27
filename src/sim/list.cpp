// The list that nearly everything of the game is kept in: by position, or by an id that stays.
#include "sim/list.h"
#include <algorithm>
#include <cstring>
#include "sim/host.h"
#include "sim/lock.h"

namespace pc2::sim {
namespace {
constexpr int32_t kGrowth = 20;
template <class T> T* allocate(uint32_t entries) { return static_cast<T*>(host().allocate(entries * 4)); }
} // namespace

void List::create(uint32_t room) {
    vtable = host().vtable(Class::List);
    items = nullptr; ids = nullptr;
    if (room) {
        items = allocate<uint32_t>(room);
        ids = allocate<int32_t>(room);
        std::fill_n(ids.get(), room, 0);
    }
    count = live = 0;
    capacity = int32_t(room);
    next_id = kFirstId;
}
void List::clear() {
    if (items) host().release(items.get());
    if (ids) host().release(ids.get());
    items = nullptr; ids = nullptr;
    count = capacity = live = 0;
    next_id = kFirstId;
}
void List::destroy() {
    vtable = host().vtable(Class::List);
    if (items) host().release(items.get());
    if (ids) host().release(ids.get());
}

void List::make_room() {
    if (count < capacity) return;
    if (!items) {
        items = allocate<uint32_t>(kGrowth);
        ids = allocate<int32_t>(kGrowth);
    } else {
        uint32_t* const more_items = allocate<uint32_t>(uint32_t(capacity + kGrowth));
        std::copy_n(items.get(), capacity, more_items);
        int32_t* const more_ids = allocate<int32_t>(uint32_t(capacity + kGrowth));
        std::copy_n(ids.get(), capacity, more_ids);
        host().release_later(items.get());
        host().release_later(ids.get());
        shared(ids.value) = address_of(more_ids);
        shared(items.value) = address_of(more_items);
    }
    capacity += kGrowth;
}
int32_t List::add(uint32_t item) {
    {
        const Locked lock(host().list_lock());
        make_room();
        items[count] = item;
        ids[count] = next_id;
        ++next_id; ++live;
        shared(count) = count + 1;
    }
    return next_id - 1;
}
int32_t List::add(uint32_t item, int32_t id) {
    const Locked lock(host().list_lock());
    make_room();
    items[count] = item;
    ids[count] = id;
    ++live;
    shared(count) = count + 1;
    if (id >= next_id) next_id = id + 1;
    return id;
}

bool List::remove(int32_t position_or_id) {
    if (position_or_id >= kFirstId) {
        const Locked lock(host().list_lock());
        const int32_t* const end = ids.get() + count;
        const int32_t* const it = std::find(static_cast<const int32_t*>(ids.get()), end, position_or_id);
        if (count <= 0 || it == end) return false;
        remove(int32_t(it - ids.get()));
        return true;
    }
    // The limit is the capacity: a position behind the last entry also takes one away. Callers never pass one.
    if (position_or_id < 0 || position_or_id >= capacity) return false;
    const Locked lock(host().list_lock());
    --live; --count;
    if (const int32_t behind = capacity - position_or_id - 1; behind > 0) {
        std::memmove(&ids[position_or_id], &ids[position_or_id + 1], size_t(behind) * 4);
        std::memmove(&items[position_or_id], &items[position_or_id + 1], size_t(behind) * 4);
    }
    return true;
}
bool List::remove_item(uint32_t item) {
    const Locked lock(host().list_lock());
    const int32_t position = position_of(item);
    if (position < 0) return false;
    remove(position);
    return true;
}

uint32_t List::find(int32_t position_or_id, int32_t* other) const {
    if (position_or_id < kFirstId) {
        if (position_or_id < 0 || position_or_id >= shared(count)) return 0;    // the number before the table, which may just grow
        if (other) *other = ids[position_or_id];
        return from_address<const uint32_t>(shared(items.value))[position_or_id];
    }
    const int32_t entries = shared(count);
    if (!entries) return 0;
    const auto* const ids = from_address<const int32_t>(shared(this->ids.value));
    const auto found = [&](int32_t position) { if (other) *other = position; return from_address<const uint32_t>(shared(items.value))[position]; };
    int32_t low = 0, high = entries - 1;
    while (low < high - 1) {
        const int32_t middle = (low + high) >> 1;
        if (ids[middle] == position_or_id) return found(middle);
        (ids[middle] > position_or_id ? high : low) = middle;
    }
    if (ids[low] == position_or_id) return found(low);
    if (ids[high] == position_or_id) return found(high);
    return 0;
}
int32_t List::position_of(uint32_t item) const {
    for (int32_t i = 0; i < count; ++i) if (items[i] == item) return i;
    return -1;
}
int32_t List::id_of(uint32_t item) const {
    const int32_t position = position_of(item);
    return position < 0 ? -1 : ids[position];
}
void List::to_position(int32_t& id) const {
    if (id < kFirstId) return;
    for (int32_t i = 0; i < count; ++i) if (ids[i] == id) id = i;
}
} // namespace pc2::sim
