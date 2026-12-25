#pragma once
// While original and native code work on the same objects, these keep the original's layout: 32-bit pointers, fixed offsets.
#include <atomic>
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

// A number that threads use without a lock, to tell each other something: the work before it is written is done for whoever reads it. The original
// simply writes and reads it, and on x86-64 this does the same. Only the compiler may not move other work past it.
template <class T> class Shared {
public:
    Shared() = default;
    Shared(const Shared&) = default;
    Shared& operator=(const Shared& o) { *this = T(o); return *this; }
    operator T() const { return std::atomic_ref(const_cast<T&>(value_)).load(std::memory_order_acquire); }
    T operator=(T v) { std::atomic_ref(value_).store(v, std::memory_order_release); return v; }
private:
    T value_;
};
template <class T> Shared<T>& shared(T& number) { return reinterpret_cast<Shared<T>&>(number); }
template <class T> const Shared<T>& shared(const T& number) { return reinterpret_cast<const Shared<T>&>(number); }
// Changes a number that several threads change at the same time, such as the money of a company. The original can lose one of the changes.
template <class T, class Change> void change_shared(T& number, Change change) {
    const std::atomic_ref shared_number(number);
    T before = shared_number.load(std::memory_order_relaxed);
    while (!shared_number.compare_exchange_weak(before, change(before))) {}
}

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
