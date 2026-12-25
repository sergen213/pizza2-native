#include "runtime/heap_check.h"
#ifdef PC2_CHECKED_HEAP
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <pthread.h>
#include <sanitizer/common_interface_defs.h>

namespace pc2::guest::heap_check {
namespace {
using Stack = std::array<uintptr_t, 14>;                // return addresses; the rest is 0
struct Block { uint32_t bytes, allocated_by, freed_by; bool freed; Stack allocated_at, freed_at; };
std::map<addr, Block>& g_blocks = *new std::map<addr, Block>;
std::mutex g_mutex;                                     // a report can come while the heap is locked

uintptr_t end_of_stack() {
    pthread_attr_t a;
    void* begin = nullptr;
    size_t bytes = 0;
    if (pthread_getattr_np(pthread_self(), &a)) return 0;
    pthread_attr_getstack(&a, &begin, &bytes);
    pthread_attr_destroy(&a);
    return reinterpret_cast<uintptr_t>(begin) + bytes;
}
PC2_UNCHECKED Stack callers() {                         // along the frame pointers; the build must have them
    thread_local const uintptr_t end = end_of_stack();
    Stack s{};
    auto frame = reinterpret_cast<uintptr_t>(__builtin_frame_address(0));
    for (uintptr_t& at : s) {
        const auto* const f = reinterpret_cast<const uintptr_t*>(frame);
        at = f[1];
        if (f[0] <= frame || f[0] % 16 || f[0] + 16 > end) break;
        frame = f[0];
    }
    return s;
}
void print(const char* what, uint32_t thread, const Stack& s) {
    std::fprintf(stderr, "%s by thread %#x here:\n", what, thread);
    for (const uintptr_t at : s) {
        if (!at) break;
        char text[512];
        __sanitizer_symbolize_pc(reinterpret_cast<void*>(at - 1), "    %f %S", text, sizeof text);
        std::fprintf(stderr, "%s\n", text);
    }
}
void describe_block(addr at) {
    const std::lock_guard lock(g_mutex);
    auto it = g_blocks.upper_bound(at + 32);            // a little before a block counts as this block, too
    if (it == g_blocks.begin()) return;
    const auto& [start, b] = *--it;
    std::fprintf(stderr, "game heap: %#x is %lld bytes from the start of the %s block %#x of %u bytes\n", at, static_cast<long long>(at) - start, b.freed ? "FREED" : "used", start, b.bytes);
    print("allocated", b.allocated_by, b.allocated_at);
    if (b.freed) print("freed", b.freed_by, b.freed_at);
}
void on_report(const char* text) {
    const char* const at = std::strstr(text, "on address ");
    const uint64_t address = at ? std::strtoull(at + 11, nullptr, 16) : 0;
    if (address && address <= ~addr(0)) describe_block(addr(address));
}
} // namespace

void allocated(addr block, uint32_t bytes) {
    static const bool once = (__asan_set_error_report_callback(on_report), true);
    (void)once;
    const std::lock_guard lock(g_mutex);
    g_blocks[block] = {bytes, current_thread_id(), 0, false, callers(), {}};
}
void freed(addr block) {
    const std::lock_guard lock(g_mutex);
    Block& b = g_blocks[block];
    b.freed = true;
    b.freed_by = current_thread_id();
    b.freed_at = callers();
}
void forgotten(addr block) {
    const std::lock_guard lock(g_mutex);
    g_blocks.erase(block);
}
void invalid_free(addr a) {
    std::fprintf(stderr, "ERROR: game heap: %#x is freed, but is no block in use\n", a);
    __sanitizer_print_stack_trace();
    describe_block(a);
    const char* const options = std::getenv("ASAN_OPTIONS");
    if (!options || !std::strstr(options, "halt_on_error=0")) std::abort();
}
} // namespace pc2::guest::heap_check
#endif
