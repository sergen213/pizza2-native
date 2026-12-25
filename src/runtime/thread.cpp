#include <atomic>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <pthread.h>
#include <ucontext.h>
#include "core/log.h"
#include "runtime/internal.h"
#include "runtime/sync.h"

namespace pc2::guest {
namespace {
constexpr size_t kSignalStackBytes = 64 * 1024;
thread_local Thread* t_thread = nullptr;
thread_local uint32_t t_error = 0;
std::atomic<uint32_t> g_next_id{0x100};
std::atomic<bool> g_exited{false}, g_crashed{false};
std::atomic<uint32_t> g_exit_code{0};
void (*g_crash_hook)(const char*) = nullptr;
struct sigaction g_previous[65];

void run(Thread& t) {
    jmp_buf end;
    t.end = &end;
    if (!_setjmp(end)) t.exit_code = thiscall(t.entry, 0, {t.param});
}
struct StartArgs { Thread* thread; ThreadObject* object; };
void* thread_main(void* arg) {
    const std::unique_ptr<StartArgs> start(static_cast<StartArgs*>(arg));
    Thread* const t = t_thread = start->thread;
    t->signal_stack = std::malloc(kSignalStackBytes);
    stack_t signals{};
    signals.ss_sp = t->signal_stack;
    signals.ss_size = kSignalStackBytes;
    sigaltstack(&signals, nullptr);
    t->stack_base = alloc_pages(t->stack_size);
    if (t->stack_base && (!g_original || g_original->attach(*t))) {
        start->object->wait_resumed();
        run(*t);
    } else request_exit(3);
    if (t->is_main) request_exit(t->exit_code);
    start->object->finish(t->exit_code);
    start->object->release();
    if (g_original) g_original->detach(*t);
    if (t->stack_base) free_pages(t->stack_base, t->stack_size);
    signals.ss_flags = SS_DISABLE;
    sigaltstack(&signals, nullptr);
    std::free(t->signal_stack);
    t_thread = nullptr;
    delete t;
    return nullptr;
}
uint32_t spawn(addr entry, addr param, uint32_t stack, bool suspended, uint32_t* id, bool is_main) {
    if (!init_memory()) return 0;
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
    const int rc = pthread_create(&p, &attr, thread_main, new StartArgs{t, object});
    pthread_attr_destroy(&attr);
    if (rc) { log::error(log::Cat::Compat, "cannot start a thread of the game: {}", std::strerror(rc)); handles().close(handle); return 0; }
    return handle;
}

// ---- faults ------------------------------------------------------------------------------------------
void on_signal(int sig, siginfo_t* info, void* context) {
    const Thread* const t = t_thread;
    if (!t) { sigaction(sig, &g_previous[sig], nullptr); return; }  // not ours: it happens again, and the previous handler gets it
    if (!begin_fault()) { std::signal(sig, SIG_DFL); return; }
    const auto& registers = static_cast<ucontext_t*>(context)->uc_mcontext.gregs;
    end_fault(std::format("signal {} ({}) at {:#x}, address {:#x}, thread {:#x}\n{}", sig, sigabbrev_np(sig), uint64_t(registers[REG_RIP]),
        uint64_t(reinterpret_cast<uintptr_t>(info->si_addr)), t->id, describe_calls(t->native_call)));
}
void install_signal_handlers() {
    struct sigaction action{};
    action.sa_sigaction = on_signal;
    action.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_NODEFER;
    for (const int s : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGTRAP}) sigaction(s, &action, &g_previous[s]);
}
} // namespace

bool begin_fault() { return !g_crashed.exchange(true); }
void end_fault(const std::string& report) {
    log::error(log::Cat::Compat, "fault in the game: {}", report);
    if (g_crash_hook) g_crash_hook(report.c_str());
    g_exit_code = 0xc0000005;
    g_exited = true;
    sigset_t none;
    sigemptyset(&none);
    for (;;) sigsuspend(&none);
}

Thread* current() { return t_thread; }
uint32_t current_thread_id() { return t_thread ? t_thread->id : 0; }
uint32_t last_error() { return t_error; }
void set_last_error(uint32_t e) { t_error = e; }

uint32_t create_thread(addr entry, addr param, uint32_t stack, bool suspended, uint32_t* id) { return spawn(entry, param, stack, suspended, id, false); }
void exit_thread(uint32_t code) {
    t_thread->exit_code = code;
    longjmp(*t_thread->end, 1);
}
bool start(addr first_function, uint32_t stack_bytes, std::string& error) {
    if (!g_original) install_signal_handlers();
    if (spawn(first_function, 0, stack_bytes, false, nullptr, true)) return true;
    error = "cannot start the game's main thread";
    return false;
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
