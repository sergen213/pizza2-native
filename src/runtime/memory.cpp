#include "core/log.h"
#include "runtime/heap_check.h"
#include "runtime/internal.h"
#include <algorithm>
#include <bit>
#include <cerrno>
#include <deque>
#include <map>
#include <mutex>
#include <sys/mman.h>

namespace pc2::guest {
namespace {
std::mutex g_mutex;
bool g_ready = false;
addr g_code_next = kCodeBase;

// Page allocator: free ranges keyed by start, coalesced on release.
std::map<addr, uint32_t>& g_free_pages = *new std::map<addr, uint32_t>; // never destroyed: guest threads may outlive main()

// Heap: a 16-byte header before every block, free lists per size class. Blocks above kLarge get their own pages.
struct Header { uint32_t size, cls; uint32_t magic; uint32_t next; };
static_assert(sizeof(Header) == 16);
constexpr uint32_t kUsed = 0xa110ca7e, kFree = 0xdeadf4ee, kLarge = 1u << 20, kLargeClass = ~0u, kChunk = 4u << 20;
constexpr int kClasses = 64 + 8 * 11;
addr g_free[kClasses];
addr g_bump = 0, g_bump_end = 0;
constexpr uint32_t kBeforeBlock = heap_check::kOn ? 32 : 16;      // the header is the end of it

int class_of(uint32_t n) { // 16-byte steps to 1 KiB, then eight steps per power of two
    if (n <= 1024) return int((n + 15) / 16) - 1;
    const int shift = std::bit_width(n - 1) - 1;
    return 64 + (shift - 10) * 8 + int((n - 1 - (1u << shift)) >> (shift - 3));
}
uint32_t class_size(int c) {
    if (c < 64) return uint32_t(c + 1) * 16;
    const int shift = 10 + (c - 64) / 8;
    return (1u << shift) + (uint32_t((c - 64) % 8) + 1) * (1u << (shift - 3));
}

addr take_pages(uint32_t bytes, addr wanted) {
    if (wanted) {
        auto it = g_free_pages.upper_bound(wanted);
        if (it == g_free_pages.begin()) return 0;
        --it;
        const addr start = it->first; const uint32_t len = it->second;
        if (uint64_t(wanted) + bytes > uint64_t(start) + len) return 0;
        g_free_pages.erase(it);
        if (wanted > start) g_free_pages[start] = wanted - start;
        if (start + len > wanted + bytes) g_free_pages[wanted + bytes] = start + len - wanted - bytes;
        return wanted;
    }
    for (auto it = g_free_pages.begin(); it != g_free_pages.end(); ++it) {
        if (it->second < bytes) continue;
        const addr start = it->first; const uint32_t len = it->second;
        g_free_pages.erase(it);
        if (len > bytes) g_free_pages[start + bytes] = len - bytes;
        return start;
    }
    return 0;
}
void give_pages(addr a, uint32_t bytes) {
    auto next = g_free_pages.lower_bound(a);
    if (next != g_free_pages.end() && a + bytes == next->first) { bytes += next->second; next = g_free_pages.erase(next); }
    if (next != g_free_pages.begin())
        if (auto prev = std::prev(next); prev->first + prev->second == a) { prev->second += bytes; return; }
    g_free_pages[a] = bytes;
}
// VirtualAlloc granularity is 64 KiB; guest allocators rely on it.
constexpr uint32_t round_pages(size_t n) { return uint32_t((n + 0xffff) & ~size_t(0xffff)); }
Header& header(addr a) { return ref<Header>(a - 16); }

PC2_UNCHECKED void reuse(addr a) {                      // gives a freed block back
    Header& h = header(a);
    if (h.cls == kLargeClass) { free_pages(a - kBeforeBlock, size_t(h.size) + kBeforeBlock + heap_check::kAfterBlock); return; }
    std::lock_guard lock(g_mutex);
    h.next = g_free[h.cls];
    g_free[h.cls] = a;
}
// Freed blocks wait here while the heap is checked, so that a late use finds them closed. Returns one whose time is over, or 0.
PC2_UNCHECKED addr keep_for_a_while(addr a) {
    static std::deque<addr>& kept = *new std::deque<addr>;
    static uint64_t bytes = 0;
    std::lock_guard lock(g_mutex);
    kept.push_back(a);
    bytes += header(a).size;
    if (bytes <= heap_check::kKeptBytes) return 0;
    const addr first = kept.front();
    kept.pop_front();
    bytes -= header(first).size;
    heap_check::forgotten(first);
    return first;
}
} // namespace

bool init_memory() {
    std::lock_guard lock(g_mutex);
    if (g_ready) return true;
    const auto map = [](addr a, size_t n, int prot) {
        void* p = mmap(ptr(a), n, prot, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED_NOREPLACE, -1, 0);
        if (p == ptr(a)) return true;
        log::error(log::Cat::Compat, "cannot reserve guest memory at {:#x}: {}", a, std::strerror(errno));
        if (p != MAP_FAILED) munmap(p, n);
        return false;
    };
    // Placeholder for the fixed-base executable: graphics drivers also like low addresses and must not take it first.
    if (!map(kImageBase, kCodeBase - kImageBase, PROT_NONE)) return false;
    if (!map(kCodeBase, kCodeSize, PROT_READ | PROT_WRITE | PROT_EXEC)) return false;
    if (!map(kArenaBase, kArenaEnd - kArenaBase, PROT_READ | PROT_WRITE)) return false;
    heap_check::close(kArenaBase, kArenaEnd - kArenaBase);
    g_free_pages[kArenaBase] = kArenaEnd - kArenaBase;
    g_ready = true;
    return true;
}

addr alloc_code(size_t bytes) {
    std::lock_guard lock(g_mutex);
    const addr a = g_code_next;
    g_code_next += addr((bytes + 15) & ~size_t(15));
    return g_code_next <= kCodeBase + kCodeSize ? a : 0;
}

addr alloc_pages(size_t bytes, bool executable, addr wanted) {
    if (!bytes || bytes > kArenaEnd - kArenaBase) return 0;
    const uint32_t n = round_pages(bytes);
    std::lock_guard lock(g_mutex);
    const addr a = take_pages(n, wanted);
    if (a) heap_check::open(a, n);
    if (a && executable) mprotect(ptr(a), n, PROT_READ | PROT_WRITE | PROT_EXEC);
    return a;
}
void free_pages(addr a, size_t bytes) {
    if (!a) return;
    const uint32_t n = round_pages(bytes);
    std::lock_guard lock(g_mutex);
    // Fresh zero pages for the next owner, and no stale execute permission.
    mmap(ptr(a), n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE | MAP_FIXED, -1, 0);
    heap_check::close(a, n);
    give_pages(a, n);
}

PC2_UNCHECKED addr alloc(size_t bytes, bool zero) {
    if (bytes > 0x60000000) return 0;
    const uint32_t n = std::max<uint32_t>(uint32_t(bytes), 1), with_end = n + heap_check::kAfterBlock;
    if (with_end > kLarge) {
        const addr p = alloc_pages(size_t(with_end) + kBeforeBlock);
        if (!p) return 0;
        const addr a = p + kBeforeBlock;
        header(a) = {n, kLargeClass, kUsed, 0};
        if constexpr (heap_check::kOn) {
            heap_check::close(p, kBeforeBlock);
            heap_check::close(a + n, round_pages(size_t(with_end) + kBeforeBlock) - kBeforeBlock - n);
            heap_check::allocated(a, n);
        }
        return a;
    }
    const int c = class_of(with_end);
    const uint32_t room = class_size(c);
    addr a;
    {
        std::lock_guard lock(g_mutex);
        if ((a = g_free[c])) g_free[c] = header(a).next;
        else {
            if (g_bump + room + kBeforeBlock > g_bump_end || !g_bump) {
                const addr chunk = take_pages(kChunk, 0);
                if (!chunk) return 0;
                g_bump = chunk; g_bump_end = chunk + kChunk;
            }
            a = g_bump + kBeforeBlock;
            g_bump += room + kBeforeBlock;
        }
        header(a) = {n, uint32_t(c), kUsed, 0};
        heap_check::allocated(a, n);
        heap_check::open(a, n);
    }
    if (zero) std::memset(ptr(a), 0, n);
    return a;
}
PC2_UNCHECKED void free(addr a) {
    if (!a) return;
    Header& h = header(a);
    if (h.magic != kUsed) {
        log::warn(log::Cat::Compat, "guest frees invalid block {:#x}", a);
        heap_check::invalid_free(a);
        return;
    }
    h.magic = kFree;
    if constexpr (heap_check::kOn) {
        heap_check::freed(a);
        heap_check::close(a, h.size);
        a = keep_for_a_while(a);
        if (!a) return;
    }
    reuse(a);
}
PC2_UNCHECKED size_t alloc_size(addr a) { return a && header(a).magic == kUsed ? header(a).size : size_t(-1); }
PC2_UNCHECKED addr realloc(addr a, size_t bytes, bool zero) {
    if (!a) return alloc(bytes, zero);
    Header& h = header(a);
    if (h.magic != kUsed) return 0;
    const uint32_t old = h.size;
    if (!heap_check::kOn && h.cls != kLargeClass && bytes && bytes <= class_size(int(h.cls))) {
        if (zero && bytes > old) std::memset(ptr<uint8_t>(a) + old, 0, bytes - old);
        h.size = uint32_t(bytes);
        return a;
    }
    const addr b = alloc(bytes, false);
    if (!b) return 0;
    std::memcpy(ptr(b), ptr(a), std::min<size_t>(old, bytes));
    if (zero && bytes > old) std::memset(ptr<uint8_t>(b) + old, 0, bytes - old);
    free(a);
    return b;
}
addr strdup(std::string_view s) {
    const addr a = alloc(s.size() + 1, false);
    if (a) { std::memcpy(ptr(a), s.data(), s.size()); ref<char>(a + addr(s.size())) = 0; }
    return a;
}
} // namespace pc2::guest
