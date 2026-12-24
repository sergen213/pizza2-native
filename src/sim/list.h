#pragma once
#include "sim/object.h"

namespace pc2::sim {
// The original's list of pointers or numbers. Every entry has an id that stays valid when others are removed. Ids begin at
// kFirstId, so functions that take a position also take an id and tell them apart by size.
struct List {
    static constexpr int32_t kFirstId = 100'000;

    uint32_t vtable;
    Ptr<uint32_t> items;
    Ptr<int32_t> ids;
    int32_t count, capacity;
    int32_t live;                               // always equal to count
    int32_t next_id;

    void create(uint32_t room);                 // constructor
    void clear();
    void destroy();                             // destructor; the fields keep their values
    int32_t add(uint32_t item);                 // returns the id
    int32_t add(uint32_t item, int32_t id);     // for saved games
    bool remove(int32_t position_or_id);
    bool remove_item(uint32_t item);
    // The entry, or 0. A search by id needs ascending ids. other receives the position for an id, and the id for a position.
    uint32_t find(int32_t position_or_id, int32_t* other = nullptr) const;
    int32_t position_of(uint32_t item) const;   // -1 when absent
    int32_t id_of(uint32_t item) const;         // -1 when absent
    void to_position(int32_t& id) const;        // leaves positions and unknown ids alone

    int32_t add(const void* item) { return add(address_of(item)); }
    template <class T> T* at(int32_t position_or_id) const { return from_address<T>(find(position_or_id)); }
private:
    void make_room();
};
static_assert(sizeof(List) == 0x1c);
} // namespace pc2::sim
