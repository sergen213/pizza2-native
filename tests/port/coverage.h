#pragma once
#include <csignal>
#include <cstring>
#include <fstream>
#include <string>
#include <sys/mman.h>
#include <ucontext.h>
#include <vector>
#include "runtime/guest.h"

namespace pc2::live {
using guest::addr, guest::ref;
// Which instructions of the original ran: a breakpoint at the beginning of every block of code, gone after the first use. The list
// of blocks comes from a disassembler; without it nothing is measured.
struct Coverage {
    static constexpr size_t kBlocks = 8192;
    uint8_t reached[kBlocks], proven[kBlocks];
};
inline Coverage* g_coverage;
inline std::vector<addr> g_blocks;
inline std::vector<uint8_t> g_first_byte;

__attribute__((no_stack_protector)) inline void on_breakpoint(int, siginfo_t*, void* context) { // on the guest's thread state
    auto& regs = static_cast<ucontext_t*>(context)->uc_mcontext.gregs;
    const addr at = addr(regs[REG_RIP] - 1);
    const addr* const blocks = g_blocks.data();
    size_t low = 0, high = g_blocks.size();
    while (high - low > 1) {
        const size_t middle = (low + high) / 2;
        if (blocks[middle] <= at) low = middle; else high = middle;
    }
    g_coverage->reached[low] = 1;
    *reinterpret_cast<volatile uint8_t*>(uintptr_t(guest::ptr<uint8_t>(at))) = g_first_byte.data()[low];
    regs[REG_RIP] = int64_t(at);
}
inline void read_blocks() {
    const char* const list = std::getenv("PC2_BLOCKS");
    if (!list) return;
    std::ifstream in(list);
    for (addr a; in >> std::hex >> a;) {
        g_blocks.push_back(a);
        g_first_byte.push_back(ref<uint8_t>(a));
    }
    g_coverage = static_cast<Coverage*>(mmap(nullptr, sizeof(Coverage), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0));
}
inline void write_coverage() {
    if (!g_coverage) return;
    std::ofstream out(std::getenv("PC2_BLOCKS") + std::string(".proven"), std::ios::app);
    for (size_t i = 0; i < g_blocks.size(); ++i) if (g_coverage->proven[i]) out << std::hex << g_blocks[i] << '\n';
}

inline void watch_original_code() {
    struct sigaction action{};
    action.sa_sigaction = on_breakpoint;
    action.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigaction(SIGTRAP, &action, nullptr);
    for (size_t i = 0; i < g_blocks.size(); ++i) if (!g_coverage->proven[i]) ref<uint8_t>(g_blocks[i]) = 0xcc;
}
inline void begin_coverage() { if (g_coverage) std::memset(g_coverage->reached, 0, sizeof g_coverage->reached); }
inline void count_as_proven() { if (g_coverage) for (size_t i = 0; i < Coverage::kBlocks; ++i) g_coverage->proven[i] |= g_coverage->reached[i]; }
} // namespace pc2::live
