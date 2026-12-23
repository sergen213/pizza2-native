#include "core/log.h"
#include "runtime/internal.h"
#include <algorithm>
#include <map>
#include <mutex>
#include <utility>

namespace pc2::guest {
void patch(addr where, std::span<const uint8_t> expected, std::span<const uint8_t> bytes) {
    if (!std::equal(expected.begin(), expected.end(), ptr<uint8_t>(where))) {
        log::error(log::Cat::Compat, "patch at {:#x} skipped: the code there is not the verified build", where);
        return;
    }
    std::memcpy(ptr(where), bytes.data(), bytes.size());
}

addr hook(addr function, const char* name, Handler handler, uint32_t arg_bytes, uint32_t prologue_bytes) {
    // Entry points that are already hooked: the new handler runs first and its original is the previous handler.
    static std::mutex mutex;
    static std::map<addr, addr> hooked;
    std::lock_guard lock(mutex);
    const addr thunk = make_thunk(name, handler, arg_bytes);
    if (const auto it = hooked.find(function); it != hooked.end() && thunk) {
        const addr previous = std::exchange(it->second, thunk);
        const uint32_t rel = thunk - (function + 5);
        std::memcpy(ptr<uint8_t>(function) + 1, &rel, 4);
        return previous;
    }
    const addr original = alloc_code(prologue_bytes + 5);
    if (!original || !thunk || prologue_bytes < 5) return 0;
    hooked[function] = thunk;
    uint8_t* o = ptr<uint8_t>(original);
    std::memcpy(o, ptr(function), prologue_bytes);
    const auto jump = [](addr at, addr to) {
        uint8_t* p = ptr<uint8_t>(at);
        const uint32_t rel = to - (at + 5);
        p[0] = 0xe9;
        std::memcpy(p + 1, &rel, 4);
    };
    jump(original + prologue_bytes, function + prologue_bytes);
    jump(function, thunk);
    std::memset(ptr<uint8_t>(function) + 5, 0x90, prologue_bytes - 5);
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
