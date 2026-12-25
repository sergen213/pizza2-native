#pragma once
// AddressSanitizer knows nothing about the heap in memory.cpp. In a build with it the heap marks every byte that belongs to no block, keeps
// freed blocks for a while before it uses them again, and adds to a report where the block was allocated and freed.
#include "runtime/guest.h"
#if defined(__SANITIZE_ADDRESS__)
#define PC2_CHECKED_HEAP 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define PC2_CHECKED_HEAP 1
#endif
#endif
#ifdef PC2_CHECKED_HEAP
#include <sanitizer/asan_interface.h>
#define PC2_UNCHECKED __attribute__((no_sanitize("address")))   // may touch the headers of blocks
#else
#define PC2_UNCHECKED
#endif

namespace pc2::guest::heap_check {
#ifdef PC2_CHECKED_HEAP
constexpr bool kOn = true;
constexpr uint32_t kAfterBlock = 32;                    // closed bytes behind every block, at least
constexpr uint64_t kKeptBytes = 128u << 20;             // of freed blocks
inline void close(addr a, size_t bytes) { ASAN_POISON_MEMORY_REGION(ptr(a), bytes); }
inline void open(addr a, size_t bytes) { ASAN_UNPOISON_MEMORY_REGION(ptr(a), bytes); }
// These three under the lock of the heap.
void allocated(addr block, uint32_t bytes);
void freed(addr block);
void forgotten(addr block);
void invalid_free(addr);                                // ends the program, unless ASan's halt_on_error is 0
#else
constexpr bool kOn = false;
constexpr uint32_t kAfterBlock = 0;
constexpr uint64_t kKeptBytes = 0;
inline void close(addr, size_t) {}
inline void open(addr, size_t) {}
inline void allocated(addr, uint32_t) {}
inline void freed(addr) {}
inline void forgotten(addr) {}
inline void invalid_free(addr) {}
#endif
} // namespace pc2::guest::heap_check
