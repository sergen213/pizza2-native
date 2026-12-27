#pragma once
#include <cstdint>
#include "sim/random.h"

namespace pc2::sim {
struct Lock;

// classes that native code creates; add as needed
enum class Class { List, Map, Furniture, Restaurant, Topping, Recipe, Warehouse, Account, NameTable, Employee, Building, Car, City, Archives, Timers, ListEntry,
    Company, Influence, FurnitureType, Ingredient, Surface, Sprite, Picture, ChangedArea, Person, Player, AdCampaign, Rivals, Goals, Missions, Medal,
    AnimationSet, Lock, SpriteBase, SpriteLibrary, Messages };

// What all native game code may use from its surroundings. Needs of a single part go into that part's own ports interface.
class Host {
public:
    virtual void* allocate(uint32_t bytes) = 0;         // game memory, not cleared
    virtual void release(void*) = 0;                    // nullptr is allowed
    virtual void destroy(void* object) = 0;             // through its virtual destructor, with its memory; nullptr is allowed
    // For memory that another thread may just be reading without a lock, as in the original: a table that a larger one has replaced, or a window
    // that is closed while somebody sends it news. It stays for a time that is much longer than any such use.
    virtual void release_later(void*) = 0;
    // For what the original forgets to give back. Where it runs beside the native functions, this does nothing, so that both use the same memory.
    virtual void release_forgotten(void*) = 0;
    virtual void create_section(void*) = 0;             // 24 bytes; for Lock
    virtual void destroy_section(void*) = 0;
    virtual void enter(void* section) = 0;              // recursive
    virtual void leave(void* section) = 0;
    virtual uint32_t thread_id() = 0;
    virtual uint32_t& random_state() = 0;               // of the calling thread
    virtual uint32_t vtable(Class) = 0;                 // original code still calls virtual functions of shared objects
    virtual Lock& list_lock() = 0;
protected:
    ~Host() = default;
};
void set_host(Host&);
Host& host();
inline Random random() { return Random(host().random_state()); }
} // namespace pc2::sim
