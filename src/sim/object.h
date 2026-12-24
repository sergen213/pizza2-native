#pragma once
// While original and native code work on the same objects, these keep the original's layout: 32-bit pointers, fixed offsets.
#include <cstddef>
#include <cstdint>

namespace pc2::sim {
// A 32-bit pointer. All game memory lies below 4 GiB.
template <class T> struct Ptr {
    uint32_t value = 0;
    Ptr() = default;
    Ptr(T* p) : value(uint32_t(reinterpret_cast<uintptr_t>(p))) {}
    T* get() const { return reinterpret_cast<T*>(uintptr_t(value)); }
    T* operator->() const { return get(); }
    T& operator*() const { return *get(); }
    T& operator[](ptrdiff_t i) const { return get()[i]; }
    explicit operator bool() const { return value != 0; }
    bool operator==(const Ptr&) const = default;
};
static_assert(sizeof(Ptr<int>) == 4);
template <class T> T* from_address(uint32_t a) { return reinterpret_cast<T*>(uintptr_t(a)); }
inline uint32_t address_of(const void* p) { return uint32_t(reinterpret_cast<uintptr_t>(p)); }

// Base of the original's classes. A class lists the fields that are understood, one line each:
//     struct Company : Object { int32_t& number() { return field<int32_t>(0x4c); } };
// Never create or copy such an object as a C++ value; its size is not known to the compiler.
struct Object {
    Object() = delete;
    Object(const Object&) = delete;
    Object& operator=(const Object&) = delete;
    uint32_t& vtable() { return field<uint32_t>(0); }
    template <class T> T& field(size_t offset) { return *reinterpret_cast<T*>(reinterpret_cast<std::byte*>(this) + offset); }
};
} // namespace pc2::sim
