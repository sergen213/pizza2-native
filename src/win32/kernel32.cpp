#include "win32/internal.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <cerrno>
#include <ctime>
#include <linux/futex.h>
#include <map>
#include <mutex>
#include <strings.h>
#include <sys/syscall.h>
#include <thread>
#include <unistd.h>
#ifdef __SANITIZE_THREAD__
#include <sanitizer/tsan_interface.h>
#endif

namespace pc2::win32 {
Options g_options;
Host* g_host = nullptr;

namespace {
int64_t monotonic_ns() { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 1'000'000'000LL + t.tv_nsec; }
const int64_t g_epoch = monotonic_ns();

// ---- process and environment --------------------------------------------------------------------------
uint32_t GetVersion() { return 0x08930005; }                    // Windows 2000: the CRT then uses HeapAlloc directly
uint32_t GetVersionExA(uint32_t* v) { v[1] = 5; v[2] = 0; v[3] = 2195; v[4] = 2; ptr<char>(to_guest(v + 5))[0] = 0; return 1; }
addr GetCommandLineA() { static const addr a = guest::strdup(std::string("\"") + kGuestDir + "\\fastfood2.exe\""); return a; }
void GetStartupInfoA(uint32_t* s) { std::memset(s, 0, 68); s[0] = 68; }
uint32_t GetModuleHandleA(const char* name) {
    if (!name) return find_module("")->base;
    if (const Module* m = find_module(name)) return m->base;
    if (!has_module(name)) { set_last_error(126); return 0; }
    // System modules have no image; the handle only needs to be stable and to work with GetProcAddress.
    static std::mutex mutex;
    static std::map<std::string, addr, std::less<>> fake;
    std::lock_guard l(mutex);
    auto [it, fresh] = fake.try_emplace(name, 0);
    if (fresh) it->second = guest::strdup(name);
    return it->second;
}
uint32_t LoadLibraryA(const char* name) { return GetModuleHandleA(name); }
uint32_t FreeLibrary(uint32_t) { return 1; }
uint32_t GetProcAddress(uint32_t module, const char* name) {
    const uint32_t key = to_guest(name);
    if (const Module* const m = find_module(""); m && m->base == module) return key < 0x10000 ? module_export(*m, "", key) : module_export(*m, name);
    const addr f = key < 0x10000 ? find_export(ptr<char>(module), "#" + std::to_string(key)) : find_export(ptr<char>(module), name);
    if (!f) set_last_error(127);
    return f;
}
uint32_t GetModuleFileNameA(uint32_t, char* out, uint32_t size) {
    const std::string s = std::string(kGuestDir) + "\\fastfood2.exe";
    if (!size) return 0;
    const uint32_t n = std::min<uint32_t>(uint32_t(s.size()), size - 1);
    std::memcpy(out, s.data(), n); out[n] = 0;
    return n;
}
addr GetEnvironmentStrings() { return alloc(4); }
addr GetEnvironmentStringsW() { return alloc(4); }
uint32_t FreeEnvironmentStringsA(uint32_t a) { guest::free(a); return 1; }
uint32_t FreeEnvironmentStringsW(uint32_t a) { guest::free(a); return 1; }
uint32_t GetEnvironmentVariableA(const char*, char* out, uint32_t n) { if (n) out[0] = 0; set_last_error(203); return 0; }
uint32_t SetEnvironmentVariableA(const char*, const char*) { return 1; }
uint32_t GetCurrentProcess() { return 0xffffffff; }
uint32_t GetCurrentThread() { return 0xfffffffe; }
uint32_t GetCurrentProcessId() { return uint32_t(getpid()); }
uint32_t GetCurrentThreadId() { return current_thread_id(); }
void ExitProcess(uint32_t code) { request_exit(code); exit_thread(code); }
uint32_t TerminateProcess(uint32_t, uint32_t code) { ExitProcess(code); return 1; }
uint32_t GetLastError() { return last_error(); }
void SetLastError(uint32_t e) { set_last_error(e); }
uint32_t SetErrorMode(uint32_t) { return 0; }
uint32_t SetUnhandledExceptionFilter(uint32_t) { return 0; }
uint32_t UnhandledExceptionFilter(uint32_t) { return 1; }
uint32_t IsBadPtr(uint32_t p, uint32_t) { return p < 0x10000 || p >= 0x7fff0000; }
uint32_t IsBadCodePtr(uint32_t p) { return IsBadPtr(p, 1); }
void GlobalMemoryStatus(uint32_t* m) {
    // Fixed plausible values: the original treats sizes as signed 32-bit numbers.
    constexpr uint32_t MiB = 1u << 20;
    const uint32_t v[8] = {32, 25, 512 * MiB, 384 * MiB, 1024 * MiB, 896 * MiB, 0x7ffe0000, 0x70000000};
    std::memcpy(m, v, sizeof v);
}
uint32_t IsProcessorFeaturePresent(uint32_t f) { return f == 3 /* MMX */ || f == 8 /* RDTSC */; }

// ---- memory ---------------------------------------------------------------------------------------------
uint32_t HeapCreate(uint32_t, uint32_t, uint32_t) { return 0x00a70000; }
uint32_t HeapDestroy(uint32_t) { return 1; }
addr HeapAlloc(uint32_t, uint32_t flags, uint32_t n) { return alloc(n, flags & 8); }
addr HeapReAlloc(uint32_t, uint32_t flags, addr p, uint32_t n) {
    if (flags & 0x10) { const size_t have = alloc_size(p); if (have == size_t(-1) || n > have) return 0; }
    return guest::realloc(p, n, flags & 8);
}
uint32_t HeapFree(uint32_t, uint32_t, addr p) { guest::free(p); return 1; }
uint32_t HeapSize(uint32_t, uint32_t, addr p) { return uint32_t(alloc_size(p)); }
addr VirtualAlloc(addr where, uint32_t n, uint32_t type, uint32_t) {
    if (where && !(type & 0x2000)) return where;                // commit inside a reservation: already usable
    return alloc_pages(n, false, where & ~0xffffu);
}
uint32_t VirtualFree(addr, uint32_t, uint32_t) { return 1; }    // sizes are unknown here; only the CRT's small-block heap would call it

// ---- threads and synchronisation -----------------------------------------------------------------------
uint32_t CreateThread(uint32_t, uint32_t stack, addr entry, addr param, uint32_t flags, uint32_t* id) {
    return create_thread(entry, param, stack ? stack : 0x100000, flags & 4, id);
}
uint32_t ResumeThread(uint32_t h) { auto t = handles().as<ThreadObject>(h); return t ? t->resume() : ~0u; }
void ExitThread(uint32_t code) { exit_thread(code); }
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
uint32_t ResetEvent(uint32_t h) { auto e = handles().as<EventObject>(h); if (!e) return 0; e->reset(); return 1; }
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
int32_t InterlockedIncrement(int32_t* v) { return std::atomic_ref(*v).fetch_add(1) + 1; }
int32_t InterlockedDecrement(int32_t* v) { return std::atomic_ref(*v).fetch_sub(1) - 1; }

std::mutex g_tls_mutex;
uint32_t g_tls_next = 0;
thread_local std::array<uint32_t, 64> t_tls{};
uint32_t TlsAlloc() { std::lock_guard l(g_tls_mutex); return g_tls_next < 64 ? g_tls_next++ : ~0u; }
uint32_t TlsGetValue(uint32_t i) { set_last_error(0); return i < 64 ? t_tls[i] : 0; }
uint32_t TlsSetValue(uint32_t i, uint32_t v) { if (i >= 64) return 0; t_tls[i] = v; return 1; }
uint32_t TlsFree(uint32_t) { return 1; }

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
uint32_t GetTimeZoneInformation(uint8_t* z) {
    std::memset(z, 0, 172);
    const time_t now = time(nullptr);
    tm v; localtime_r(&now, &v);
    const int32_t bias = int32_t(-v.tm_gmtoff / 60);
    std::memcpy(z, &bias, 4);
    return 0;
}

// ---- resources -------------------------------------------------------------------------------------------
// Handles are the address of the 16-byte resource data entry.
uint32_t find_resource_dir(addr base, addr dir, const char* key) {
    const uint32_t named = ref<uint16_t>(dir + 12), ids = ref<uint16_t>(dir + 14);
    const uint32_t id = to_guest(key);
    for (uint32_t i = 0; i < named + ids; ++i) {
        const uint32_t name = ref<uint32_t>(dir + 16 + i * 8), child = ref<uint32_t>(dir + 20 + i * 8);
        bool match = !key;
        if (key && id < 0x10000) match = name == id;
        else if (key && (name >> 31)) {
            const addr s = base + (name & 0x7fffffff);
            const uint32_t n = ref<uint16_t>(s);
            match = std::strlen(key) == n;
            for (uint32_t k = 0; match && k < n; ++k) match = toupper(key[k]) == toupper(ref<uint16_t>(s + 2 + k * 2));
        }
        if (match) return child;
    }
    return 0;
}
uint32_t FindResourceA(uint32_t module, const char* name, const char* type) {
    const addr image = module ? module : find_module("")->base;
    const addr nt = image + ref<uint32_t>(image + 0x3c);
    const addr base = image + ref<uint32_t>(nt + 24 + 96 + 16);
    uint32_t at = find_resource_dir(base, base, type);
    if (at >> 31) at = find_resource_dir(base, base + (at & 0x7fffffff), name);
    if (at >> 31) at = find_resource_dir(base, base + (at & 0x7fffffff), nullptr);
    if (!at) { set_last_error(1814); return 0; }
    return base + at;
}
uint32_t LoadResource(uint32_t module, uint32_t res) { return res ? (module ? module : find_module("")->base) + ref<uint32_t>(res) : 0; }
uint32_t LockResource(uint32_t data) { return data; }
uint32_t SizeofResource(uint32_t, uint32_t res) { return res ? ref<uint32_t>(res + 4) : 0; }

void RtlUnwind(uint32_t, uint32_t, uint32_t, uint32_t) { log::error(Cat::Compat, "RtlUnwind called"); }
void RaiseException(uint32_t code, uint32_t, uint32_t, uint32_t) {
    log::error(Cat::Compat, "the game raised exception {:#x}", code);
    ExitProcess(code);
}
void OutputDebugStringA(const char* s) { log::debug(Cat::Compat, "debug output: {}", s); }
} // namespace

void create_critical_section(void* section) { InitializeCriticalSection(static_cast<CriticalSection*>(section)); }
void destroy_critical_section(void* section) { DeleteCriticalSection(static_cast<CriticalSection*>(section)); }
void enter_critical_section(void* section) { EnterCriticalSection(static_cast<CriticalSection*>(section)); }
void leave_critical_section(void* section) { LeaveCriticalSection(static_cast<CriticalSection*>(section)); }

uint32_t now_ms() { return uint32_t((monotonic_ns() - g_epoch) / 1'000'000 + 60'000); }

void register_kernel32() {
    constexpr const char* k = "kernel32";
    PC2_EXPORT(k, GetVersion); PC2_EXPORT(k, GetVersionExA); PC2_EXPORT(k, GetCommandLineA); PC2_EXPORT(k, GetStartupInfoA);
    PC2_EXPORT(k, GetModuleHandleA); PC2_EXPORT(k, LoadLibraryA); PC2_EXPORT(k, FreeLibrary); PC2_EXPORT(k, GetProcAddress); PC2_EXPORT(k, GetModuleFileNameA);
    PC2_EXPORT(k, GetEnvironmentStrings); PC2_EXPORT(k, GetEnvironmentStringsW); PC2_EXPORT(k, FreeEnvironmentStringsA); PC2_EXPORT(k, FreeEnvironmentStringsW);
    PC2_EXPORT(k, GetEnvironmentVariableA); PC2_EXPORT(k, SetEnvironmentVariableA);
    PC2_EXPORT(k, GetCurrentProcess); PC2_EXPORT(k, GetCurrentThread); PC2_EXPORT(k, GetCurrentProcessId); PC2_EXPORT(k, GetCurrentThreadId);
    PC2_EXPORT(k, ExitProcess); PC2_EXPORT(k, TerminateProcess); PC2_EXPORT(k, GetLastError); PC2_EXPORT(k, SetLastError); PC2_EXPORT(k, SetErrorMode);
    PC2_EXPORT(k, SetUnhandledExceptionFilter); PC2_EXPORT(k, UnhandledExceptionFilter); PC2_EXPORT(k, IsBadCodePtr);
    export_symbol(k, "IsBadReadPtr", stdcall_thunk<IsBadPtr>("IsBadReadPtr")); export_symbol(k, "IsBadWritePtr", stdcall_thunk<IsBadPtr>("IsBadWritePtr"));
    PC2_EXPORT(k, GlobalMemoryStatus); PC2_EXPORT(k, IsProcessorFeaturePresent);
    PC2_EXPORT(k, HeapCreate); PC2_EXPORT(k, HeapDestroy); PC2_EXPORT(k, HeapAlloc); PC2_EXPORT(k, HeapReAlloc); PC2_EXPORT(k, HeapFree); PC2_EXPORT(k, HeapSize);
    PC2_EXPORT(k, VirtualAlloc); PC2_EXPORT(k, VirtualFree);
    PC2_EXPORT(k, CreateThread); PC2_EXPORT(k, ResumeThread); PC2_EXPORT(k, ExitThread); PC2_EXPORT(k, CloseHandle); PC2_EXPORT(k, Sleep);
    PC2_EXPORT(k, CreateEventA); PC2_EXPORT(k, SetEvent); PC2_EXPORT(k, ResetEvent); PC2_EXPORT(k, WaitForSingleObject); PC2_EXPORT(k, WaitForMultipleObjects);
    PC2_EXPORT(k, InitializeCriticalSection); PC2_EXPORT(k, DeleteCriticalSection); PC2_EXPORT(k, EnterCriticalSection); PC2_EXPORT(k, LeaveCriticalSection);
    PC2_EXPORT(k, InterlockedIncrement); PC2_EXPORT(k, InterlockedDecrement);
    PC2_EXPORT(k, TlsAlloc); PC2_EXPORT(k, TlsGetValue); PC2_EXPORT(k, TlsSetValue); PC2_EXPORT(k, TlsFree);
    PC2_EXPORT(k, QueryPerformanceFrequency); PC2_EXPORT(k, QueryPerformanceCounter); PC2_EXPORT(k, GetLocalTime); PC2_EXPORT(k, GetTimeZoneInformation);
    PC2_EXPORT(k, FindResourceA); PC2_EXPORT(k, LoadResource); PC2_EXPORT(k, LockResource); PC2_EXPORT(k, SizeofResource);
    PC2_EXPORT(k, RtlUnwind); PC2_EXPORT(k, RaiseException); PC2_EXPORT(k, OutputDebugStringA);
}

void install(const Options& o, Host& host) {
    init_memory();
    g_options = o;
    g_host = &host;
    register_kernel32();
    register_files();
    register_locale();
    register_user32();
    register_misc();
    register_ddraw();
}
void shutdown() { shutdown_audio(); flush_registry(); }
} // namespace pc2::win32
