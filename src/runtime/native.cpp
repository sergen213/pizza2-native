// Without the original program. Its functions keep their addresses, but only as numbers: a native function takes its place behind the number with
// replace_function(), and call() finds it there. There is no 32-bit code and no program in memory, only the space of its variables.
#include <algorithm>
#include <array>
#include <cstdio>
#include <deque>
#include <mutex>
#include <sys/mman.h>
#include <utility>
#include "core/log.h"
#include "runtime/heap_check.h"
#include "runtime/internal.h"

namespace pc2::guest {
namespace {
bool g_has_program = true;
std::array<addr, kProgramCodeEnd - kProgramCode> g_functions;  // the thunk behind every number; 0: not native
std::string g_missing;                                          // written once, before the end of the program is requested
std::mutex g_missing_mutex;

bool is_number_of_function(addr a) { return a >= kProgramCode && a < kProgramCodeEnd; }
bool is_thunk(addr a) { return a >= kCodeBase && a < kCodeBase + kCodeSize; }

[[noreturn]] void end_at_missing(addr function, const NativeCall* outer, const std::source_location& from) {
    std::string text = std::format("The function {:#x} of the original program has no native version yet. It was called by {} ({}:{})", function, from.function_name(), from.file_name(), from.line());
    for (const NativeCall* c = outer; c; c = c->outer) text += std::format("\n  in {} ({:#x})", c->name, c->function);
    log::error(log::Cat::Compat, "{}", text);
    {
        const std::lock_guard lock(g_missing_mutex);
        if (g_missing.empty()) g_missing = std::move(text);
    }
    request_exit(kMissingFunction);
    exit_thread(kMissingFunction);
}
void call_missing(Call& c) {                // what a hook finds behind it when there is no native function
    end_at_missing(addr(std::strtoul(c.name, nullptr, 16)), current()->native_call, std::source_location::current());
}
} // namespace

bool has_program() { return g_has_program; }
std::string missing_function() {
    const std::lock_guard lock(g_missing_mutex);
    return g_missing;
}

bool begin_without_program(std::string& error) {
    if (!init_memory()) { error = "the low 4 GiB of the address space are not available"; return false; }
    // The rest of the program's place stays closed: whoever still reads its code or constants is found at once.
    const auto open = [](addr from, addr end) {
        return mmap(ptr(from), end - from, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) == ptr(from);
    };
    if (!open(kProgramTables, kProgramTablesEnd) || !open(kProgramVariables, kProgramVariablesEnd)) { error = "out of memory"; return false; }
    mprotect(ptr(kCodeBase), kCodeSize, PROT_READ | PROT_WRITE);
    g_has_program = false;
    init_thunks();
    install_signal_handlers();
    return true;
}
bool start_without_program(addr first_function, uint32_t stack_bytes, std::string& error) {
    if (spawn(first_function, 0, stack_bytes, false, nullptr, true, {})) return true;
    error = "cannot start the game's main thread";
    return false;
}

addr native_function(addr function) { return is_number_of_function(function) ? g_functions[function - kProgramCode] : 0; }
addr set_native_function(addr function, addr thunk) {
    if (!is_number_of_function(function)) return 0;
    addr& entry = g_functions[function - kProgramCode];
    if (const addr before = std::exchange(entry, thunk)) return before;
    static std::deque<std::string> names;       // stay for the process lifetime
    return make_thunk(names.emplace_back(std::format("{:#x}", function)).c_str(), call_missing, 0);
}

// The arguments lie on the thread's stack below 4 GiB, as with original code: handlers pass on addresses of them.
uint32_t call_native(addr function, uint32_t ecx, std::initializer_list<uint32_t> args, const std::source_location& from) {
    Thread* const t = current();
    if (has_exited()) exit_thread(0);           // the process is going away; stop at the next call
    const addr target = is_thunk(function) ? function : native_function(function);
    if (!target) end_at_missing(function, t->native_call, from);
    const addr top = t->host_rsp ? reinterpret_cast<const Regs*>(t->host_rsp - kRegsRoom)->esp : t->stack_base + t->stack_size - 64;
    const addr stack = ((top - 64) & ~15u) - addr(args.size() * 4);
    std::ranges::copy(args, ptr<uint32_t>(stack));
    const addr behind = stack + addr(args.size() * 4);
    heap_check::close(behind, top - behind);    // who takes more arguments than there are is found

    struct alignas(16) Frame { Regs regs; std::byte unused[kRegsRoom - sizeof(Regs)]; } frame{};
    static_assert(sizeof(Frame) == kRegsRoom);
    frame.regs.ecx = ecx;
    frame.regs.esp = stack;
    const Thunk& thunk = thunk_at(target);
    const NativeCall call{t->native_call, function, thunk.name};
    const uint64_t outer = std::exchange(t->host_rsp, uint64_t(reinterpret_cast<uintptr_t>(&frame + 1)));
    t->native_call = &call;
    t->last_call = thunk.name;
    Call c{frame.regs, ptr<uint32_t>(stack), thunk.name};
    thunk.handler(c);
    heap_check::open(behind, top - behind);
    t->native_call = call.outer;
    t->host_rsp = outer;
    return frame.regs.eax;
}
std::string describe_calls(const NativeCall* c) {
    std::string text;
    for (; c; c = c->outer) text += std::format("  in {} ({:#x})\n", c->name, c->function);
    return text;
}
} // namespace pc2::guest
