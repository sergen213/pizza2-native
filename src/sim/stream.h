#pragma once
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
} // namespace pc2::sim
