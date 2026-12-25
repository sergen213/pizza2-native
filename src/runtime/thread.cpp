#include "core/log.h"
#include "runtime/internal.h"
#include "runtime/sync.h"
#include <array>
#include <asm/ldt.h>
#include <asm/prctl.h>
#include <atomic>
#include <csignal>
#include <cstdlib>
#include <mutex>
#include <pthread.h>
#include <sys/auxv.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <vector>

namespace pc2::guest {
extern "C" { __attribute__((visibility("hidden"))) extern uint32_t pc2_has_fsgsbase; }
namespace {
constexpr uint32_t kMaxThunks = 16384;
std::array<Thunk, kMaxThunks> g_thunks;
std::atomic<uint32_t> g_thunk_count{0};
addr g_tramp_thunk = 0, g_return_stub = 0;
thread_local Thread* t_thread = nullptr;
thread_local uint32_t t_host_error = 0;
std::atomic<uint32_t> g_next_id{0x100};
std::mutex g_ldt_mutex;
std::vector<int>& g_ldt_free = *new std::vector<int>; // never destroyed: guest threads may outlive main()
int g_ldt_next = 0;
addr g_peb = 0;
bool g_trace = false;

std::atomic<bool> g_exited{false}, g_crashed{false};
std::atomic<uint32_t> g_exit_code{0};
void (*g_crash_hook)(const char*) = nullptr;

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

bool attach(Thread* t) {
    syscall(SYS_arch_prctl, ARCH_GET_FS, &t->host_fs);
    if (!has_program()) return (t->stack_base = alloc_pages(t->stack_size)) != 0;
    t->teb = alloc_pages(0x10000);
    t->stack_base = alloc_pages(t->stack_size);
    if (!t->teb || !t->stack_base) return false;
    const addr teb = addr(t->teb);
    int index;
    {
        std::lock_guard lock(g_ldt_mutex);
        if (g_ldt_free.empty()) index = g_ldt_next++;
        else { index = g_ldt_free.back(); g_ldt_free.pop_back(); }
        const int sel = set_ldt(index, teb);
        if (sel < 0) {
            log::error(log::Cat::Compat, "modify_ldt failed ({}). 32-bit segments are required: check that the kernel has "
                       "CONFIG_MODIFY_LDT_SYSCALL and that no sandbox filters it.", std::strerror(errno));
            return false;
        }
        t->selector = uint32_t(sel);
    }
    ref<uint32_t>(teb + 0x00) = 0xffffffff;                      // end of the SEH chain
    ref<uint32_t>(teb + 0x04) = t->stack_base + t->stack_size;
    ref<uint32_t>(teb + 0x08) = t->stack_base;
    ref<uint32_t>(teb + 0x18) = teb;
    ref<uint32_t>(teb + 0x20) = uint32_t(getpid());
    ref<uint32_t>(teb + 0x24) = t->id;
    ref<uint32_t>(teb + 0x2c) = teb + 0x1000;
    ref<uint32_t>(teb + 0x30) = g_peb;
    ref<uint64_t>(teb + kTebThread) = uint64_t(reinterpret_cast<uintptr_t>(t));
    if (!pc2_has_fsgsbase) return true;
    // Load the selector once so its limit and type are valid; afterwards only the base is switched.
    asm volatile("mov %0, %%fs\n wrfsbase %1" : : "r"(t->selector), "r"(t->host_fs));
    return true;
}
void detach(Thread* t) {
    if (has_program()) {
        asm volatile("mov %0, %%fs" : : "r"(0));
        syscall(SYS_arch_prctl, ARCH_SET_FS, t->host_fs);
        std::lock_guard lock(g_ldt_mutex);
        g_ldt_free.push_back(int(t->selector >> 3));
    }
    if (t->stack_base) free_pages(t->stack_base, t->stack_size);
    if (t->teb) free_pages(addr(t->teb), 0x10000);
    if (t->altstack) {
        stack_t off{}; off.ss_flags = SS_DISABLE;
        sigaltstack(&off, nullptr);
        std::free(t->altstack);
    }
}

void run_native(Thread* t) {
    jmp_buf end;
    t->end = &end;
    if (!_setjmp(end)) t->exit_code = thiscall(t->entry, 0, {t->param});
}

struct StartArgs { Thread* thread; ThreadObject* object; std::vector<std::pair<addr, addr>> dlls; };

void* thread_main(void* arg) {
    std::unique_ptr<StartArgs> start(static_cast<StartArgs*>(arg));
    Thread* t = start->thread;
    t_thread = t;
    setup_altstack(t);
    const bool ok = attach(t);
    if (!ok) request_exit(3);
    if (ok) {
        start->object->wait_resumed();
        if (!has_program()) run_native(t);
        else {
            for (auto [base, entry] : start->dlls) call(entry, {base, 1, 1});
            Regs r{};
            r.eip = t->entry;
            r.esp = t->stack_base + t->stack_size - 64;
            ref<uint32_t>(r.esp) = return_stub();
            ref<uint32_t>(r.esp + 4) = t->param;
            r.eflags = 0x202;
            // exit_thread() resumes right after this call with t->exit_code already set.
            t->base_rsp = 0;
            r.ecx = 0x5eed;
            pc2_enter(t, &r);
            if (!t->base_rsp || r.ecx != 0) t->exit_code = r.eax;
        }
    }
    if (t->is_main) request_exit(t->exit_code);
    start->object->finish(t->exit_code);
    start->object->release();
    detach(t);
    t_thread = nullptr;
    delete t;
    return nullptr;
}

} // namespace
uint32_t spawn(addr entry, addr param, uint32_t stack, bool suspended, uint32_t* id, bool is_main, std::vector<std::pair<addr, addr>> dlls) {
    if (!init_memory()) return 0;
    init_thunks();
    auto* t = new Thread;
    t->id = g_next_id.fetch_add(4);
    t->entry = entry; t->param = param;
    t->stack_size = std::max<uint32_t>((stack + 0xffff) & ~0xffffu, 0x100000);
    t->is_main = is_main;
    if (id) *id = t->id;
    auto* object = new ThreadObject(suspended);
    object->id = t->id;
    const uint32_t handle = handles().add(object);     // takes one reference
    object->retain();                                  // the running thread's reference
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    pthread_attr_setstacksize(&attr, 2 << 20);
    pthread_t p;
    const int rc = pthread_create(&p, &attr, thread_main, new StartArgs{t, object, std::move(dlls)});
    pthread_attr_destroy(&attr);
    if (rc) { log::error(log::Cat::Compat, "cannot start guest thread: {}", std::strerror(rc)); handles().close(handle); return 0; }
    return handle;
}
namespace {

// ---- faults ------------------------------------------------------------------------------------------
constexpr size_t kAltSize = 64 * 1024;
struct sigaction g_previous[65];

// Runs with the guest's FS base when the fault happened in guest code, so nothing here may touch TLS
// (including the stack protector) until the host base is back.
__attribute__((no_stack_protector, no_sanitize("address"))) void on_signal(int sig, siginfo_t* info, void* uc_void) {
    Thread* t = *reinterpret_cast<Thread**>(reinterpret_cast<uintptr_t>(__builtin_frame_address(0)) & ~(kAltSize - 1));
    asm volatile("syscall" : : "a"(158), "D"(0x1002), "S"(t->host_fs) : "rcx", "r11", "memory");
    auto* uc = static_cast<ucontext_t*>(uc_void);
    const auto& g = uc->uc_mcontext.gregs;
    const uint16_t cs = uint16_t(g[REG_CSGSFS]);
    if (g_crashed.exchange(true)) { signal(sig, SIG_DFL); return; }
    std::string report = std::format("signal {} ({}) at {:#x}, address {:#x}, thread {:#x}, {} code, last host call {}\n", sig, sigabbrev_np(sig),
        uint64_t(g[REG_RIP]), uint64_t(reinterpret_cast<uintptr_t>(info->si_addr)), t->id, cs == 0x23 ? "guest" : "host", t->last_call);
    addr esp = 0;
    if (cs == 0x23) {
        esp = addr(g[REG_RSP]);
        report += std::format("  eip {}\n  eax {:08x} ebx {:08x} ecx {:08x} edx {:08x} esi {:08x} edi {:08x} ebp {:08x} esp {:08x}\n", describe(addr(g[REG_RIP])),
            uint32_t(g[REG_RAX]), uint32_t(g[REG_RBX]), uint32_t(g[REG_RCX]), uint32_t(g[REG_RDX]), uint32_t(g[REG_RSI]), uint32_t(g[REG_RDI]), uint32_t(g[REG_RBP]), esp);
    } else if (!has_program()) {
        report += describe_calls(t->native_call);
    } else if (t->host_rsp) {
        const Regs& r = *reinterpret_cast<const Regs*>(t->host_rsp - 48);
        esp = r.esp;
        report += std::format("  called from {}\n", describe(r.eip));
    }
    if (esp >= t->stack_base && esp < t->stack_base + t->stack_size) {
        report += "  stack:";
        int shown = 0;
        for (addr a = esp & ~3u; a < t->stack_base + t->stack_size && shown < 24; a += 4) {
            const addr v = ref<addr>(a);
            const Module* m = find_module("");
            if (!m || v < m->base + 0x1005 || v >= m->base + 0x15b000) continue;
            const uint8_t* c = ptr<uint8_t>(v);
            if (c[-5] == 0xe8 || c[-6] == 0xff || c[-3] == 0xff || c[-2] == 0xff) { report += std::format(" {:x}", v); ++shown; }
        }
        report += '\n';
    }
    log::error(log::Cat::Compat, "guest process fault: {}", report);
    if (g_crash_hook) g_crash_hook(report.c_str());
    if (cs == 0x23 || !has_program()) { // stop this guest thread, keep the host alive to show the message and exit cleanly
        g_exit_code = 0xc0000005;
        g_exited = true;
        sigset_t none; sigemptyset(&none);
        for (;;) sigsuspend(&none);
    }
    sigaction(sig, &g_previous[sig], nullptr); // a host bug: let the default action produce a core
}
} // namespace

void setup_altstack(Thread* t) {
    t->altstack = std::aligned_alloc(kAltSize, kAltSize);
    *static_cast<Thread**>(t->altstack) = t;
    stack_t ss{};
    ss.ss_sp = static_cast<char*>(t->altstack) + 64;
    ss.ss_size = kAltSize - 64;
    sigaltstack(&ss, nullptr);
}
void install_signal_handlers() {
    static std::once_flag once;
    std::call_once(once, [] {
        // The handler is only correct on guest threads; others keep the previous disposition through the wrapper.
        struct sigaction sa{};
        sa.sa_sigaction = [](int s, siginfo_t* i, void* u) __attribute__((no_stack_protector, no_sanitize("address"))) {
            const auto sp = reinterpret_cast<uintptr_t>(__builtin_frame_address(0));
            stack_t ss;
            long rc;
            asm volatile("syscall" : "=a"(rc) : "0"(131L), "D"(0L), "S"(&ss) : "rcx", "r11", "memory");
            const auto lo = reinterpret_cast<uintptr_t>(ss.ss_sp);
            if (rc == 0 && ss.ss_size == kAltSize - 64 && sp >= lo && sp < lo + ss.ss_size) on_signal(s, i, u);
            else sigaction(s, &g_previous[s], nullptr);
        };
        sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_NODEFER;
        for (int s : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGTRAP}) sigaction(s, &sa, &g_previous[s]);
    });
}

void init_thunks() {
    static std::once_flag once;
    std::call_once(once, [] {
        pc2_has_fsgsbase = (getauxval(AT_HWCAP2) & 2) != 0; // HWCAP2_FSGSBASE
        g_trace = std::getenv("PC2_TRACE") != nullptr;
        g_tramp_thunk = make_long_trampoline(&pc2_thunk_entry);
        const addr leave = make_long_trampoline(&pc2_leave_entry);
        g_return_stub = alloc_code(16);
        uint8_t* p = ptr<uint8_t>(g_return_stub);
        emit_far_jump(p, leave);
        g_peb = alloc_pages(0x10000);
        ref<uint32_t>(g_peb + 0x08) = 0x400000;
    });
}
addr return_stub() { return g_return_stub; }

addr make_thunk(const char* name, Handler h, uint32_t arg_bytes) {
    if (!init_memory()) return 0;
    init_thunks();
    const uint32_t i = g_thunk_count.fetch_add(1);
    if (i >= kMaxThunks) { log::error(log::Cat::Compat, "out of thunks"); return 0; }
    g_thunks[i] = {name, h, arg_bytes};
    const addr a = alloc_code(12);
    uint8_t* p = ptr<uint8_t>(a);
    *p++ = 0x68; std::memcpy(p, &i, 4); p += 4;
    emit_far_jump(p, g_tramp_thunk);
    return a;
}

const Thunk& thunk_at(addr thunk) {
    uint32_t i;
    std::memcpy(&i, ptr(thunk + 1), 4);
    return g_thunks[i];
}

extern "C" uint32_t pc2_dispatch(Thread* t, Regs* r, uint32_t index) {
    const Thunk& info = g_thunks[index];
    t->last_call = info.name;
    if (g_exited.load(std::memory_order_relaxed)) { // the process is going away; stop at the next host call
        t->exit_code = g_exit_code;
        exit_thread(t->exit_code);
    }
    Call c{*r, ptr<uint32_t>(r->esp), info.name};
    if (g_trace) [[unlikely]] {
        const uint32_t from = r->eip;
        std::string args;
        for (uint32_t i = 0; i < std::max(info.arg_bytes / 4, 1u); ++i) args += std::format("{}{:x}", i ? "," : "", c.args[i]);
        info.handler(c);
        std::fprintf(stderr, "%x:%s(%s)=%x from %x\n", t->id, info.name, args.c_str(), r->eax, from);
    } else info.handler(c);
    return info.arg_bytes;
}

Thread* current() { return t_thread; }
bool on_guest_thread() { return t_thread != nullptr; }
addr caller_address() { return t_thread && t_thread->host_rsp ? reinterpret_cast<const Regs*>(t_thread->host_rsp - 48)->eip : 0; }
uint32_t current_thread_id() { return t_thread ? t_thread->id : 0; }
uint32_t last_error() { return t_thread && t_thread->teb ? ref<uint32_t>(addr(t_thread->teb) + 0x34) : t_host_error; }
void set_last_error(uint32_t e) { (t_thread && t_thread->teb ? ref<uint32_t>(addr(t_thread->teb) + 0x34) : t_host_error) = e; }

uint32_t thiscall(addr fn, uint32_t ecx, std::initializer_list<uint32_t> args, const std::source_location& from) {
    if (!has_program()) return call_native(fn, ecx, args, from);
    Thread* t = t_thread;
    Regs r{};
    // Below the interrupted guest frame, or at the top of a stack that has not run yet.
    const addr top = t->host_rsp ? reinterpret_cast<const Regs*>(t->host_rsp - 48)->esp - 8 : t->stack_base + t->stack_size - 64;
    addr sp = (top - 64) & ~15u;
    sp -= addr(args.size() * 4);
    uint32_t* a = ptr<uint32_t>(sp);
    for (uint32_t v : args) *a++ = v;
    sp -= 4;
    ref<uint32_t>(sp) = g_return_stub;
    r.esp = sp; r.eip = fn; r.ecx = ecx;
    pc2_enter(t, &r);
    return r.eax;
}
uint32_t call(addr fn, std::initializer_list<uint32_t> args, const std::source_location& from) { return thiscall(fn, 0, args, from); }

uint32_t create_thread(addr entry, addr param, uint32_t stack, bool suspended, uint32_t* id) { return spawn(entry, param, stack, suspended, id, false, {}); }

void exit_thread(uint32_t code) {
    Thread* t = t_thread;
    t->exit_code = code;
    if (t->end) longjmp(*t->end, 1);
    // The outermost host_rsp is found by following the chain pc2_enter pushed (saved value 16 bytes above).
    uint64_t rsp = t->host_rsp;
    while (const uint64_t outer = *reinterpret_cast<const uint64_t*>(rsp + 16)) rsp = outer;
    t->base_rsp = rsp;
    (*reinterpret_cast<Regs**>(rsp + 8))->ecx = 0;
    pc2_abandon(t);
}

bool start_main(const Module& m, uint32_t stack, std::string& error) {
    install_signal_handlers();
    std::vector<std::pair<addr, addr>> dlls;
    extern void collect_dll_entries(std::vector<std::pair<addr, addr>>&);
    collect_dll_entries(dlls);
    if (!spawn(m.entry, 0, stack, false, nullptr, true, std::move(dlls))) { error = "cannot start the game's main thread"; return false; }
    return true;
}
void request_exit(uint32_t code) {
    static std::atomic<bool> claimed{false};
    if (claimed.exchange(true)) return;
    if (!g_crashed) g_exit_code = code;               // before the flag: has_exited() reads both
    g_exited = true;
    wake_all_waiters();
}
bool has_exited(uint32_t* code) {
    if (!g_exited) return false;
    if (code) *code = g_exit_code;
    return true;
}
bool crashed() { return g_crashed; }
void set_crash_hook(void (*h)(const char*)) { g_crash_hook = h; }
} // namespace pc2::guest
