#pragma once
#include <cstddef>
#include <cstdint>

namespace pc2::sim {
// Saved games. Objects write their fields one after the other; the order is the file format.
class Writer {
public:
    virtual void write(const void* from, uint32_t bytes) = 0;
    template <class T> void put(const T& value) { write(&value, sizeof value); }
protected:
    ~Writer() = default;
};
class Reader {
public:
    virtual void read(void* to, uint32_t bytes) = 0;
    virtual void fail() = 0;                    // the file is damaged: the loader stops after the current object
    template <class T> void get(T& value) { read(&value, sizeof value); }
    template <class T> T get() { T value{}; read(&value, sizeof value); return value; }
protected:
    ~Reader() = default;
};
constexpr int32_t kMostSavedEntries = 10'000;   // a longer list means a damaged file

// A field that is in the file as it is in memory. Objects list theirs in the order of the file, for saving and for loading.
struct SavedField { void* at; uint32_t bytes; };
template <class T> SavedField saved(T& field) { return {&field, sizeof field}; }
template <class T> SavedField saved(T* first, size_t count) { return {first, uint32_t(count * sizeof(T))}; }
} // namespace pc2::sim
