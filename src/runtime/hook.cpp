#include "core/log.h"
#include "runtime/internal.h"
#include <algorithm>
#include <map>
#include <mutex>
#include <utility>

namespace pc2::guest {
namespace {
std::mutex g_hook_mutex;
std::map<addr, addr> g_hooked; // functions that begin with a jump of ours, and where it goes
std::vector<CodeChange>* g_collected;
void write_code(addr at, std::vector<uint8_t> bytes) {
    if (g_collected) g_collected->push_back({at, std::move(bytes)});
    else std::memcpy(ptr(at), bytes.data(), bytes.size());
}
std::vector<uint8_t> jump(addr at, addr to, size_t bytes = 5) {    // filled up with nop
    std::vector<uint8_t> code(bytes, 0x90);
    const uint32_t rel = to - (at + 5);
    code[0] = 0xe9;
    std::memcpy(&code[1], &rel, 4);
    return code;
}
} // namespace
void collect_code_changes(std::vector<CodeChange>* to) { std::lock_guard lock(g_hook_mutex); g_collected = to; }

void patch(addr where, std::span<const uint8_t> expected, std::span<const uint8_t> bytes) {
    if (!has_program()) return;
    if (!std::equal(expected.begin(), expected.end(), ptr<uint8_t>(where))) {
        log::error(log::Cat::Compat, "patch at {:#x} skipped: the code there is not the verified build", where);
        return;
    }
    write_code(where, {bytes.begin(), bytes.end()});
}

bool replace_function(addr function, const char* name, std::span<const uint8_t> expected, Handler handler, uint32_t arg_bytes) {
    std::lock_guard lock(g_hook_mutex);
    if (!has_program()) {
        const addr thunk = make_thunk(name, handler, arg_bytes);
        if (native_function(function) || !thunk) {
            log::error(log::Cat::Compat, "{:#x} has two native functions; {} is not used", function, name);
            return false;
        }
        set_native_function(function, thunk);
        return true;
    }
    if (g_hooked.contains(function) || !std::equal(expected.begin(), expected.end(), ptr<uint8_t>(function))) {
        log::error(log::Cat::Compat, "{:#x} is not replaced by {}: the code there is not the verified build", function, name);
        return false;
    }
    const addr thunk = make_thunk(name, handler, arg_bytes);
    if (!thunk) return false;
    write_code(function, jump(function, thunk));
    g_hooked[function] = thunk;
    return true;
}

addr entry_of(addr function) {
    if (!has_program()) return native_function(function);
    return ref<uint8_t>(function) == 0xe9 ? function + 5 + ref<uint32_t>(function + 1) : function;
}
bool is_hooked(addr function) {
    if (!has_program()) return native_function(function) != 0;
    std::lock_guard lock(g_hook_mutex);
    return g_hooked.contains(function);
}

addr hook(addr function, const char* name, Handler handler, uint32_t arg_bytes, uint32_t prologue_bytes) {
    // Entry points that are already hooked or replaced: the new handler runs first and its original is the previous handler.
    std::lock_guard lock(g_hook_mutex);
    const addr thunk = make_thunk(name, handler, arg_bytes);
    if (!has_program()) return thunk ? set_native_function(function, thunk) : 0;
    if (const auto it = g_hooked.find(function); it != g_hooked.end() && thunk) {
        const addr previous = std::exchange(it->second, thunk);
        write_code(function, jump(function, thunk));
        return previous;
    }
    const addr original = alloc_code(prologue_bytes + 5);
    if (!original || !thunk || prologue_bytes < 5) return 0;
    g_hooked[function] = thunk;
    uint8_t* o = ptr<uint8_t>(original);
    std::memcpy(o, ptr(function), prologue_bytes);
    const auto back = jump(original + prologue_bytes, function + prologue_bytes);
    std::memcpy(o + prologue_bytes, back.data(), back.size());
    write_code(function, jump(function, thunk, prologue_bytes));
    return original;
}

addr make_vtable(std::span<const addr> methods) {
    const addr v = alloc(methods.size() * 4);
    std::copy(methods.begin(), methods.end(), ptr<addr>(v));
    return v;
}
addr make_com_object(addr vtable, void* host) {
    const addr o = alloc(sizeof(ComObject));
    ref<ComObject>(o) = {vtable, 1, uint64_t(reinterpret_cast<uintptr_t>(host))};
    return o;
}
} // namespace pc2::guest
