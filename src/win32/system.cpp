// Waiting, locks and time.
#include "win32/internal.h"
#include <array>
#include <atomic>
#include <ctime>
#include <linux/futex.h>
#include <map>
#include <mutex>
#include <sys/syscall.h>
#include <unistd.h>
#ifdef __SANITIZE_THREAD__
#include <sanitizer/tsan_interface.h>
#endif

namespace pc2::win32 {
Options g_options;
Host* g_host = nullptr;

namespace {
int64_t monotonic_ns() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1'000'000'000LL + t.tv_nsec; }
// The time begins with the computer, as on Windows, and not with the program: the game seeds its random numbers with it, so otherwise chance would be
// nearly the same after every start. It begins again before a program could run into the end of 31 bits.
constexpr int64_t kPeriodNs = (1LL << 30) * 1'000'000;
const int64_t g_epoch = monotonic_ns() / kPeriodNs * kPeriodNs;

uint32_t CloseHandle(uint32_t h) { if (handles().close(h)) return 1; set_last_error(6); return 0; }
void Sleep(uint32_t ms) {
    if (!ms) { sched_yield(); return; }
    if (ms > 50) { const std::array<uint32_t, 0> none{}; wait_objects(none, false, ms); return; } // interruptible at exit
    timespec t{time_t(ms / 1000), long(ms % 1000) * 1'000'000};
    clock_nanosleep(CLOCK_MONOTONIC, 0, &t, nullptr);
}
std::mutex g_event_mutex;
std::map<std::string, EventObject*, std::less<>> g_named_events; // kept for the process lifetime
uint32_t CreateEventA(uint32_t, uint32_t manual, uint32_t initial, const char* name) {
    set_last_error(0);
    if (!name) return handles().add(new EventObject(manual, initial));
    std::lock_guard l(g_event_mutex);
    auto [it, fresh] = g_named_events.try_emplace(name, nullptr);
    if (fresh) it->second = new EventObject(manual, initial);
    else set_last_error(183);
    it->second->retain();
    return handles().add(it->second);
}
uint32_t SetEvent(uint32_t h) { auto e = handles().as<EventObject>(h); if (!e) return 0; e->set(); return 1; }
uint32_t WaitForSingleObject(uint32_t h, uint32_t ms) { return wait_objects({&h, 1}, false, ms); }
uint32_t WaitForMultipleObjects(uint32_t n, const uint32_t* h, uint32_t all, uint32_t ms) { return wait_objects({h, n}, all, ms); }

// A fair ticket lock. Windows 2000 handed critical sections over in arrival order; with an unfair lock the drawing
// thread re-acquires the menu lock for whole frames and starves the window thread, which delays mouse input.
struct CriticalSection { uint32_t debug, reserved, recursion, owner, next, serving; };
static_assert(sizeof(CriticalSection) == 24);
// So that ThreadSanitizer knows them as locks, and finds two that threads take in different order.
#ifdef __SANITIZE_THREAD__
#define PC2_TSAN(what) what
#else
#define PC2_TSAN(what)
#endif
void InitializeCriticalSection(CriticalSection* c) { *c = {}; PC2_TSAN(__tsan_mutex_create(c, 0)); }
void DeleteCriticalSection(CriticalSection* c) { PC2_TSAN(__tsan_mutex_destroy(c, 0)); *c = {}; }
void EnterCriticalSection(CriticalSection* c) {
    const uint32_t me = current_thread_id();
    if (std::atomic_ref(c->owner).load(std::memory_order_relaxed) == me) { ++c->recursion; return; }
    PC2_TSAN(__tsan_mutex_pre_lock(c, 0));
    const uint32_t ticket = std::atomic_ref(c->next).fetch_add(1);
    for (uint32_t s; (s = std::atomic_ref(c->serving).load(std::memory_order_acquire)) != ticket;)
        syscall(SYS_futex, &c->serving, FUTEX_WAIT_PRIVATE, s, nullptr, nullptr, 0);
    std::atomic_ref(c->owner).store(me, std::memory_order_relaxed);
    PC2_TSAN(__tsan_mutex_post_lock(c, 0, 1));
    c->recursion = 1;
}
void LeaveCriticalSection(CriticalSection* c) {
    if (std::atomic_ref(c->owner).load(std::memory_order_relaxed) != current_thread_id()) return;
    if (--c->recursion) return;
    PC2_TSAN(__tsan_mutex_pre_unlock(c, 0));
    std::atomic_ref(c->owner).store(0, std::memory_order_relaxed);
    const uint32_t now = std::atomic_ref(c->serving).fetch_add(1, std::memory_order_seq_cst) + 1;
    if (std::atomic_ref(c->next).load(std::memory_order_seq_cst) != now) syscall(SYS_futex, &c->serving, FUTEX_WAKE_PRIVATE, 1 << 30, nullptr, nullptr, 0);
    PC2_TSAN(__tsan_mutex_post_unlock(c, 0));
}

// ---- time ------------------------------------------------------------------------------------------------
constexpr int64_t kFrequency = 3'579'545; // the ACPI timer every contemporary machine reported
uint32_t QueryPerformanceFrequency(int64_t* f) { *f = kFrequency; return 1; }
uint32_t QueryPerformanceCounter(int64_t* c) {
    const int64_t ns = monotonic_ns() - g_epoch + 60'000'000'000LL;
    *c = ns / 1'000'000'000 * kFrequency + ns % 1'000'000'000 * kFrequency / 1'000'000'000;
    return 1;
}
struct SystemTime { uint16_t year, month, weekday, day, hour, minute, second, ms; };
void GetLocalTime(SystemTime* s) {
    timespec t; clock_gettime(CLOCK_REALTIME, &t);
    tm v; localtime_r(&t.tv_sec, &v);
    *s = {uint16_t(v.tm_year + 1900), uint16_t(v.tm_mon + 1), uint16_t(v.tm_wday), uint16_t(v.tm_mday), uint16_t(v.tm_hour), uint16_t(v.tm_min), uint16_t(v.tm_sec), uint16_t(t.tv_nsec / 1'000'000)};
}
uint32_t timeGetTime() { return now_ms(); }
} // namespace

void create_critical_section(void* section) { InitializeCriticalSection(static_cast<CriticalSection*>(section)); }
void destroy_critical_section(void* section) { DeleteCriticalSection(static_cast<CriticalSection*>(section)); }
void enter_critical_section(void* section) { EnterCriticalSection(static_cast<CriticalSection*>(section)); }
void leave_critical_section(void* section) { LeaveCriticalSection(static_cast<CriticalSection*>(section)); }

uint32_t now_ms() { return uint32_t((monotonic_ns() - g_epoch) / 1'000'000 + 60'000); }

void install(const Options& o, Host& host) {
    init_memory();
    g_options = o;
    g_host = &host;
    constexpr const char* k = "kernel32";
    PC2_EXPORT(k, CloseHandle); PC2_EXPORT(k, Sleep); PC2_EXPORT(k, CreateEventA); PC2_EXPORT(k, SetEvent); PC2_EXPORT(k, WaitForSingleObject); PC2_EXPORT(k, WaitForMultipleObjects);
    PC2_EXPORT(k, InitializeCriticalSection); PC2_EXPORT(k, DeleteCriticalSection); PC2_EXPORT(k, QueryPerformanceFrequency); PC2_EXPORT(k, QueryPerformanceCounter);
    PC2_EXPORT(k, GetLocalTime); PC2_EXPORT("winmm", timeGetTime);
    export_files();
    export_text();
    export_window();
}
void shutdown() { shutdown_audio(); flush_settings(); }
} // namespace pc2::win32
