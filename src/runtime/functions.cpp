// Native functions by number. The numbers are those of the original program; code that has none there gets one of its own, a thunk.
#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <deque>
#include <map>
#include <mutex>
#include <sys/mman.h>
#include <utility>
#include "core/log.h"
#include "runtime/heap_check.h"
#include "runtime/internal.h"

namespace pc2::guest {
OriginalCode* g_original = nullptr;
bool has_program() { return g_original != nullptr; }
namespace {
std::array<Thunk, kMaxThunks> g_thunks;
std::atomic<uint32_t> g_thunk_count{0};
std::array<addr, kProgramCodeEnd - kProgramCode> g_functions;   // the thunk behind every number; 0: none
std::mutex g_mutex;                                             // for changes of g_functions, and for g_missing
std::string g_missing;                                          // written once, before the end of the program is requested

bool is_number_of_function(addr a) { return a >= kProgramCode && a < kProgramCodeEnd; }
void call_missing(Call& c) {                                    // what a hook finds behind it when there is no function
    run_missing(addr(std::strtoul(c.name, nullptr, 16)), current()->native_call, std::source_location::current());
}
std::string library_name(std::string_view library) {
    std::string s(library);
    std::ranges::transform(s, s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    if (s.ends_with(".dll")) s.resize(s.size() - 4);
    return s;
}
std::map<std::pair<std::string, std::string>, addr> g_exports;

uint32_t call_native(addr function, uint32_t ecx, std::initializer_list<uint32_t> args, const std::source_location& from) {
    Thread* const t = current();
    if (has_exited()) exit_thread(0);           // the process is going away; stop at the next call
    const addr target = is_thunk(function) ? function : entry_of(function);
    if (!target) run_missing(function, t->native_call, from);
    const addr top = t->call ? t->call->esp : t->stack_base + t->stack_size - 64;
    const addr stack = ((top - 64) & ~15u) - addr(args.size() * 4);
    std::ranges::copy(args, ptr<uint32_t>(stack));
    const addr behind = stack + addr(args.size() * 4);
    heap_check::close(behind, top - behind);    // who takes more arguments than there are is found

    Regs regs{};
    regs.ecx = ecx;
    regs.esp = stack;
    const Thunk& thunk = thunk_at((target - kCodeBase) / kThunkBytes);
    const NativeCall call{t->native_call, function, thunk.name};
    Regs* const outer = std::exchange(t->call, &regs);
    t->native_call = &call;
    t->last_call = thunk.name;
    Call c{regs, ptr<uint32_t>(stack), thunk.name};
    thunk.handler(c);
    heap_check::open(behind, top - behind);
    t->native_call = call.outer;
    t->call = outer;
    return regs.eax;
}
} // namespace

const Thunk& thunk_at(uint32_t index) { return g_thunks[index]; }
uint32_t thunk_count() { return std::min(g_thunk_count.load(), kMaxThunks); }
addr make_thunk(const char* name, Handler handler, uint32_t arg_bytes) {
    const uint32_t i = g_thunk_count.fetch_add(1);
    if (i >= kMaxThunks) { log::error(log::Cat::Compat, "out of thunks"); return 0; }
    g_thunks[i] = {name, handler, arg_bytes};
    if (g_original) g_original->write_thunk(i);
    return thunk_address(i);
}

void export_symbol(std::string_view library, std::string_view name, addr thunk) { g_exports[{library_name(library), std::string(name)}] = thunk; }
addr find_export(std::string_view library, std::string_view name) {
    const auto it = g_exports.find({library_name(library), std::string(name)});
    return it == g_exports.end() ? 0 : it->second;
}

bool replace_function(addr function, const char* name, std::span<const uint8_t> expected, Handler handler, uint32_t arg_bytes) {
    const addr thunk = make_thunk(name, handler, arg_bytes);
    if (!thunk) return false;
    if (g_original) return g_original->replace(function, name, expected, thunk);
    const std::lock_guard lock(g_mutex);
    if (!is_number_of_function(function) || entry_of(function)) {
        log::error(log::Cat::Compat, "{:#x} has two native functions; {} is not used", function, name);
        return false;
    }
    g_functions[function - kProgramCode] = thunk;
    return true;
}
addr hook(addr function, const char* name, Handler handler, uint32_t arg_bytes) {
    const addr thunk = make_thunk(name, handler, arg_bytes);
    if (!thunk) return 0;
    if (g_original) return g_original->hook(function, thunk);
    const std::lock_guard lock(g_mutex);
    if (!is_number_of_function(function)) return 0;
    if (const addr before = std::exchange(g_functions[function - kProgramCode], thunk)) return before;
    static std::deque<std::string> names;       // stay for the process lifetime
    return make_thunk(names.emplace_back(std::format("{:#x}", function)).c_str(), call_missing, 0);
}
addr entry_of(addr function) {
    if (g_original) return g_original->entry_of(function);
    return is_number_of_function(function) ? g_functions[function - kProgramCode] : 0;
}

uint32_t thiscall(addr fn, uint32_t ecx, std::initializer_list<uint32_t> args, const std::source_location& from) {
    return g_original ? g_original->call(*current(), fn, ecx, args) : call_native(fn, ecx, args, from);
}
uint32_t call(addr fn, std::initializer_list<uint32_t> args, const std::source_location& from) { return thiscall(fn, 0, args, from); }

void run_missing(addr function, const NativeCall* outer, const std::source_location& from) {
    std::string text = std::format("The function {:#x} of the original program has no native version. It was called by {} ({}:{})", function, from.function_name(), from.file_name(), from.line());
    for (const NativeCall* c = outer; c; c = c->outer) text += std::format("\n  in {} ({:#x})", c->name, c->function);
    log::error(log::Cat::Compat, "{}", text);
    {
        const std::lock_guard lock(g_mutex);
        if (g_missing.empty()) g_missing = std::move(text);
    }
    request_exit(kMissingFunction);
    exit_thread(kMissingFunction);
}
std::string missing_function() {
    const std::lock_guard lock(g_mutex);
    return g_missing;
}
std::string describe_calls(const NativeCall* c) {
    std::string text;
    for (; c; c = c->outer) text += std::format("  in {} ({:#x})\n", c->name, c->function);
    return text;
}

bool begin(std::string& error) {
    if (!init_memory()) { error = "the low 4 GiB of the address space are not available"; return false; }
    // The rest of the program's place stays closed: whoever still reads its code or constants is found at once.
    const auto open = [](addr from, addr end) {
        return mmap(ptr(from), end - from, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) == ptr(from);
    };
    if (!open(kProgramTables, kProgramTablesEnd) || !open(kProgramVariables, kProgramVariablesEnd)) { error = "out of memory"; return false; }
    return true;
}
} // namespace pc2::guest
