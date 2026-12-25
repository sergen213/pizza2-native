// Runs the 32-bit code of the original on the threads of the game, and changes it.
#include <algorithm>
#include <asm/ldt.h>
#include <asm/prctl.h>
#include <atomic>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <sys/auxv.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <ucontext.h>
#include <unistd.h>
#include <utility>
#include "core/log.h"
#include "original.h"
#include "runtime/internal.h"

namespace pc2::guest {
namespace {
// What a thread needs for the switch between both kinds of code. Layout shared with switch.S.
struct Processor {
    uint64_t host_rsp = 0;      // 0   host stack to use when the original calls out
    uint64_t host_fs = 0;       // 8   glibc's FS base
    uint64_t teb = 0;           // 16  the original's FS base
    uint16_t host_cw = 0x37f;   // 24
    uint16_t guest_cw = 0x27f;  // 26  Windows starts threads with 53-bit x87 precision
    uint32_t selector = 0;      // 28  LDT selector for the TEB
    Thread* thread = nullptr;
    void* signal_stack = nullptr;
};
static_assert(offsetof(Processor, selector) == 28);
constexpr uint32_t kTebProcessor = 0xf70;                       // TEB slot holding the Processor*
constexpr uint32_t kTebBytes = 0x10000;
constexpr uint16_t kCode32 = 0x23;                              // the code segment of 32-bit programs
} // namespace

extern "C" {
void pc2_enter(Processor*, Regs*);                              // runs the code at r->eip until it reaches the return stub
void pc2_thunk_entry();
void pc2_leave_entry();
uint32_t pc2_dispatch(Processor*, Regs*, uint32_t index);
__attribute__((visibility("hidden"))) extern uint32_t pc2_has_fsgsbase;
}

namespace {
addr g_code_next = thunk_address(kMaxThunks);
std::mutex g_code_mutex;
addr g_thunk_trampoline = 0, g_return_stub = 0, g_peb = 0;
bool g_trace = false;
std::mutex g_ldt_mutex;
std::vector<int>& g_ldt_free = *new std::vector<int>;           // never destroyed: threads of the game may outlive main()
int g_ldt_next = 0;

int set_ldt(int index, addr base) {
    user_desc d{};
    d.entry_number = unsigned(index);
    d.base_addr = base; d.limit = 0xfffff; d.seg_32bit = 1; d.limit_in_pages = 1; d.useable = 1;
    if (syscall(SYS_modify_ldt, 0x11, &d, sizeof d) != 0) return -1;
    return (index << 3) | 7;
}
void emit_far_jump(uint8_t*& p, addr target) {
    *p++ = 0xea; std::memcpy(p, &target, 4); p += 4;
    *p++ = 0x33; *p++ = 0;
}
addr make_long_trampoline(void (*fn)()) { // 64-bit: movabs r11, fn; jmp r11
    const addr a = alloc_code(16);
    uint8_t* p = ptr<uint8_t>(a);
    p[0] = 0x49; p[1] = 0xbb;
    const uint64_t f = uint64_t(reinterpret_cast<uintptr_t>(fn));
    std::memcpy(p + 2, &f, 8);
    p[10] = 0x41; p[11] = 0xff; p[12] = 0xe3;
    return a;
}

// ---- changes of the code -----------------------------------------------------------------------------
// Whole instructions at the beginnings of the functions that the game (src/game, src/mirror) hooks where the original still runs. The hooks of the wide
// view are not here: the original is only compared in the narrow one.
constexpr struct { addr function; uint32_t bytes; } kBeginnings[] = {
    {0x404af0, 7}, {0x4058d0, 7}, {0x406a90, 6}, {0x485120, 10}, {0x485140, 6}, {0x489180, 5}, {0x4a0b80, 7}, {0x525fd0, 5}, {0x527e20, 7},
    {0x53a780, 6}, {0x5358d0, 6}, {0x5374e0, 6}, {0x539380, 6}, {0x539550, 7}, {0x5395a0, 5}, {0x53d6c0, 7}, {0x53d840, 6}, {0x53dd90, 6}, {0x53cf40, 7},
    {0x5335f0, 7}, {0x537350, 6}, {0x537390, 5}, {0x52bbc0, 9}, {0x521790, 5}, {0x5219a0, 5}, {0x53e5a0, 7}, {0x52d1c0, 7}, {0x52a440, 6}, {0x51ebf0, 6},
    {0x51eb50, 6}, {0x526100, 7}, {0x48ce70, 7}, {0x4ef9e0, 5}, {0x5376b0, 6}, {0x53b300, 6}, {0x53b8f0, 9}, {0x4ea400, 5}, {0x4f4400, 7}, {0x4f4960, 5},
};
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
addr hook_code(addr function, addr thunk, uint32_t prologue_bytes) {
    // Entry points that are already hooked or replaced: the new handler runs first and its original is the previous handler.
    std::lock_guard lock(g_hook_mutex);
    if (const auto it = g_hooked.find(function); it != g_hooked.end()) {
        const addr previous = std::exchange(it->second, thunk);
        write_code(function, jump(function, thunk));
        return previous;
    }
    if (!prologue_bytes) {
        const auto known = std::ranges::find(kBeginnings, function, [](const auto& b) { return b.function; });
        if (known == std::end(kBeginnings)) { log::error(log::Cat::Compat, "{:#x} cannot be hooked: its first instructions are not known", function); return 0; }
        prologue_bytes = known->bytes;
    }
    const addr original = alloc_code(prologue_bytes + 5);
    if (!original || prologue_bytes < 5) return 0;
    g_hooked[function] = thunk;
    uint8_t* o = ptr<uint8_t>(original);
    std::memcpy(o, ptr(function), prologue_bytes);
    const auto back = jump(original + prologue_bytes, function + prologue_bytes);
    std::memcpy(o + prologue_bytes, back.data(), back.size());
    write_code(function, jump(function, thunk, prologue_bytes));
    return original;
}

// ---- the original's side of the calls ------------------------------------------------------------------
constexpr size_t kSignalStackBytes = 64 * 1024;
Processor& processor(Thread& t) { return *static_cast<Processor*>(t.original); }

struct Original32 final : OriginalCode {
    void write_thunk(uint32_t index) override {
        uint8_t* p = ptr<uint8_t>(thunk_address(index));
        *p++ = 0x68; std::memcpy(p, &index, 4); p += 4;         // push index
        emit_far_jump(p, g_thunk_trampoline);
    }
    bool attach(Thread& t) override {
        auto* const p = new Processor;
        t.original = p;
        p->thread = &t;
        syscall(SYS_arch_prctl, ARCH_GET_FS, &p->host_fs);
        // The handler finds the Processor at the beginning of its stack.
        p->signal_stack = std::aligned_alloc(kSignalStackBytes, kSignalStackBytes);
        *static_cast<Processor**>(p->signal_stack) = p;
        stack_t signals{};
        signals.ss_sp = static_cast<char*>(p->signal_stack) + 64;
        signals.ss_size = kSignalStackBytes - 64;
        sigaltstack(&signals, nullptr);

        p->teb = alloc_pages(kTebBytes);
        if (!p->teb) return false;
        const addr teb = addr(p->teb);
        {
            std::lock_guard lock(g_ldt_mutex);
            int index;
            if (g_ldt_free.empty()) index = g_ldt_next++;
            else { index = g_ldt_free.back(); g_ldt_free.pop_back(); }
            const int selector = set_ldt(index, teb);
            if (selector < 0) {
                log::error(log::Cat::Compat, "modify_ldt failed ({}): the kernel needs CONFIG_MODIFY_LDT_SYSCALL, and no sandbox may filter it", std::strerror(errno));
                return false;
            }
            p->selector = uint32_t(selector);
        }
        ref<uint32_t>(teb + 0x00) = 0xffffffff;                 // end of the SEH chain
        ref<uint32_t>(teb + 0x04) = t.stack_base + t.stack_size;
        ref<uint32_t>(teb + 0x08) = t.stack_base;
        ref<uint32_t>(teb + 0x18) = teb;
        ref<uint32_t>(teb + 0x20) = uint32_t(getpid());
        ref<uint32_t>(teb + 0x24) = t.id;
        ref<uint32_t>(teb + 0x2c) = teb + 0x1000;
        ref<uint32_t>(teb + 0x30) = g_peb;
        ref<uint64_t>(teb + kTebProcessor) = uint64_t(reinterpret_cast<uintptr_t>(p));
        // Load the selector once so its limit and type are valid; afterwards only the base is switched.
        if (pc2_has_fsgsbase) asm volatile("mov %0, %%fs\n wrfsbase %1" : : "r"(p->selector), "r"(p->host_fs));
        return true;
    }
    void detach(Thread& t) override {
        Processor& p = processor(t);
        if (p.selector) {
            asm volatile("mov %0, %%fs" : : "r"(0));
            syscall(SYS_arch_prctl, ARCH_SET_FS, p.host_fs);
            std::lock_guard lock(g_ldt_mutex);
            g_ldt_free.push_back(int(p.selector >> 3));
        }
        if (p.teb) free_pages(addr(p.teb), kTebBytes);
        stack_t off{};
        off.ss_flags = SS_DISABLE;
        sigaltstack(&off, nullptr);
        std::free(p.signal_stack);
        delete &p;
    }
    uint32_t call(Thread& t, addr function, uint32_t ecx, std::initializer_list<uint32_t> args) override {
        // Below the interrupted frame, or at the top of a stack that has not run yet.
        const addr top = t.call ? t.call->esp - 8 : t.stack_base + t.stack_size - 64;
        const addr stack = ((top - 64) & ~15u) - addr(args.size() * 4);
        std::ranges::copy(args, ptr<uint32_t>(stack));
        Regs r{};
        r.esp = stack - 4; r.eip = function; r.ecx = ecx;
        ref<uint32_t>(r.esp) = g_return_stub;
        pc2_enter(&processor(t), &r);
        return r.eax;
    }
    bool replace(addr function, const char* name, std::span<const uint8_t> expected, addr thunk) override {
        std::lock_guard lock(g_hook_mutex);
        if (g_hooked.contains(function) || !std::equal(expected.begin(), expected.end(), ptr<uint8_t>(function))) {
            log::error(log::Cat::Compat, "{:#x} is not replaced by {}: the code there is not the verified build", function, name);
            return false;
        }
        write_code(function, jump(function, thunk));
        g_hooked[function] = thunk;
        return true;
    }
    addr hook(addr function, addr thunk) override { return hook_code(function, thunk, 0); }
    addr entry_of(addr function) override { return ref<uint8_t>(function) == 0xe9 ? function + 5 + ref<uint32_t>(function + 1) : function; }
} g_original32;

// ---- faults ------------------------------------------------------------------------------------------
struct sigaction g_previous[65];

// Runs with the original's FS base when the fault happened in its code, so nothing here may touch TLS (including the stack protector) until the host
// base is back.
__attribute__((no_stack_protector, no_sanitize("address"))) void on_signal(int sig, siginfo_t* info, void* context) {
    Processor* const p = *reinterpret_cast<Processor**>(reinterpret_cast<uintptr_t>(__builtin_frame_address(0)) & ~(kSignalStackBytes - 1));
    asm volatile("syscall" : : "a"(SYS_arch_prctl), "D"(ARCH_SET_FS), "S"(p->host_fs) : "rcx", "r11", "memory");
    const Thread& t = *p->thread;
    const auto& g = static_cast<ucontext_t*>(context)->uc_mcontext.gregs;
    const bool original = uint16_t(g[REG_CSGSFS]) == kCode32;
    if (!begin_fault()) { std::signal(sig, SIG_DFL); return; }
    std::string report = std::format("signal {} ({}) at {:#x}, address {:#x}, thread {:#x}, {} code, last call out {}\n", sig, sigabbrev_np(sig),
        uint64_t(g[REG_RIP]), uint64_t(reinterpret_cast<uintptr_t>(info->si_addr)), t.id, original ? "original" : "host", t.last_call);
    addr esp = 0;
    if (original) {
        esp = addr(g[REG_RSP]);
        report += std::format("  eip {}\n  eax {:08x} ebx {:08x} ecx {:08x} edx {:08x} esi {:08x} edi {:08x} ebp {:08x} esp {:08x}\n", describe(addr(g[REG_RIP])),
            uint32_t(g[REG_RAX]), uint32_t(g[REG_RBX]), uint32_t(g[REG_RCX]), uint32_t(g[REG_RDX]), uint32_t(g[REG_RSI]), uint32_t(g[REG_RDI]), uint32_t(g[REG_RBP]), esp);
    } else if (t.call) {
        esp = t.call->esp;
        report += std::format("  called from {}\n", describe(t.call->eip));
    }
    if (esp >= t.stack_base && esp < t.stack_base + t.stack_size) {
        report += "  stack:";
        int shown = 0;
        for (addr a = esp & ~3u; a < t.stack_base + t.stack_size && shown < 24; a += 4) {
            const addr v = ref<addr>(a);
            const Module* m = find_module("");
            if (!m || v < m->base + 0x1005 || v >= m->base + 0x15b000) continue;
            const uint8_t* c = ptr<uint8_t>(v);
            if (c[-5] == 0xe8 || c[-6] == 0xff || c[-3] == 0xff || c[-2] == 0xff) { report += std::format(" {:x}", v); ++shown; }
        }
        report += '\n';
    }
    end_fault(report);
}
void install_signal_handlers() {
    // The handler is only correct on threads of the game; others keep the previous disposition through the wrapper.
    struct sigaction action{};
    action.sa_sigaction = [](int s, siginfo_t* i, void* u) __attribute__((no_stack_protector, no_sanitize("address"))) {
        const auto sp = reinterpret_cast<uintptr_t>(__builtin_frame_address(0));
        stack_t stack;
        long rc;
        asm volatile("syscall" : "=a"(rc) : "0"(long(SYS_sigaltstack)), "D"(0L), "S"(&stack) : "rcx", "r11", "memory");
        const auto low = reinterpret_cast<uintptr_t>(stack.ss_sp);
        if (rc == 0 && stack.ss_size == kSignalStackBytes - 64 && sp >= low && sp < low + stack.ss_size) on_signal(s, i, u);
        else sigaction(s, &g_previous[s], nullptr);
    };
    action.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_NODEFER;
    for (const int s : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGTRAP}) sigaction(s, &action, &g_previous[s]);
}
} // namespace

extern "C" uint32_t pc2_dispatch(Processor* p, Regs* r, uint32_t index) {
    Thread& t = *p->thread;
    const Thunk& info = thunk_at(index);
    t.last_call = info.name;
    if (uint32_t code; has_exited(&code)) exit_thread(code);    // the process is going away; stop at the next call out
    Regs* const outer = std::exchange(t.call, r);
    Call c{*r, ptr<uint32_t>(r->esp), info.name};
    if (g_trace) [[unlikely]] {
        const uint32_t from = r->eip;
        std::string args;
        for (uint32_t i = 0; i < std::max(info.arg_bytes / 4, 1u); ++i) args += std::format("{}{:x}", i ? "," : "", c.args[i]);
        info.handler(c);
        std::fprintf(stderr, "%x:%s(%s)=%x from %x\n", t.id, info.name, args.c_str(), r->eax, from);
    } else info.handler(c);
    t.call = outer;
    return info.arg_bytes;
}

void use_original_code() {
    if (g_original || !init_memory()) return;
    mprotect(ptr(kCodeBase), kCodeSize, PROT_READ | PROT_WRITE | PROT_EXEC);
    pc2_has_fsgsbase = (getauxval(AT_HWCAP2) & 2) != 0; // HWCAP2_FSGSBASE
    g_trace = std::getenv("PC2_TRACE") != nullptr;
    g_thunk_trampoline = make_long_trampoline(&pc2_thunk_entry);
    const addr leave = make_long_trampoline(&pc2_leave_entry);
    g_return_stub = alloc_code(16);
    uint8_t* p = ptr<uint8_t>(g_return_stub);
    emit_far_jump(p, leave);
    g_peb = alloc_pages(0x10000);
    ref<uint32_t>(g_peb + 0x08) = kImageBase;
    install_signal_handlers();
    for (uint32_t i = 0; i < thunk_count(); ++i) g_original32.write_thunk(i);
    g_original = &g_original32;
}

addr alloc_code(size_t bytes) {
    std::lock_guard lock(g_code_mutex);
    const addr a = g_code_next;
    g_code_next += addr((bytes + 15) & ~size_t(15));
    return g_code_next <= kCodeBase + kCodeSize ? a : 0;
}
addr caller_address() {
    const Thread* const t = current();
    return t && t->call ? t->call->eip : 0;
}

void collect_code_changes(std::vector<CodeChange>* to) { std::lock_guard lock(g_hook_mutex); g_collected = to; }
void patch(addr where, std::span<const uint8_t> expected, std::span<const uint8_t> bytes) {
    if (!std::equal(expected.begin(), expected.end(), ptr<uint8_t>(where))) {
        log::error(log::Cat::Compat, "patch at {:#x} skipped: the code there is not the verified build", where);
        return;
    }
    write_code(where, {bytes.begin(), bytes.end()});
}
addr hook(addr function, const char* name, Handler handler, uint32_t arg_bytes, uint32_t prologue_bytes) {
    const addr thunk = make_thunk(name, handler, arg_bytes);
    return thunk ? hook_code(function, thunk, prologue_bytes) : 0;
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
