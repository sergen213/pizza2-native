#pragma once
// Guest execution runtime.
//
// The user's original 32-bit module is mapped at its preferred base inside this 64-bit process and executed
// directly by the CPU through a 32-bit code segment. Guest pointers are plain addresses below 4 GiB, so host
// code reads guest memory without translation. Every operating-system service the module imports is a "thunk"
// that switches back to 64-bit code and calls a native C++ function.
//
// Handlers run on the guest thread that made the call. They must not throw, and must not touch SDL video or
// the Canvas (main thread only): post work through src/app/host.h instead.
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <initializer_list>
#include <optional>
#include <source_location>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <vector>

namespace pc2::guest {
using addr = uint32_t;

// ---- memory ---------------------------------------------------------------------------------------
template <class T = void> T* ptr(addr a) { return reinterpret_cast<T*>(uintptr_t(a)); }          // 0 -> nullptr
inline addr to_guest(const void* p) { return addr(reinterpret_cast<uintptr_t>(p)); }             // p must be guest memory
template <class T> T& ref(addr a) { return *ptr<T>(a); }

bool init_memory();                                   // reserves the guest address range; call it first in main(), before graphics drivers load
addr alloc(size_t bytes, bool zero = true);           // general heap, 16-byte aligned; 0 when exhausted
addr realloc(addr, size_t bytes, bool zero = true);
void free(addr);
size_t alloc_size(addr);
addr alloc_pages(size_t bytes, bool executable = false, addr wanted = 0); // page granular, zeroed
void free_pages(addr, size_t bytes);
addr strdup(std::string_view);                        // NUL-terminated copy on the guest heap

// Guest pointer with the guest's 4-byte layout, for use inside packed guest structs.
template <class T> struct Ptr {
    addr value = 0;
    T* get() const { return ptr<T>(value); }
    T* operator->() const { return get(); }
    T& operator*() const { return *get(); }
    explicit operator bool() const { return value != 0; }
};
static_assert(sizeof(Ptr<int>) == 4);

// ---- calls out of the guest --------------------------------------------------------------------------
// Register state at the moment of the call. eax/edx are the return value. args points at the first stack argument.
struct Regs { uint32_t eax, ecx, edx, ebx, esi, edi, ebp, esp, eflags, eip; };
struct Call { Regs& r; uint32_t* args; const char* name; };
using Handler = void (*)(Call&);

// Creates guest-callable code that runs the handler and then returns, popping arg_bytes (0 for cdecl).
addr make_thunk(const char* name, Handler, uint32_t arg_bytes);

namespace detail {
template <class T> constexpr uint32_t slots = std::is_pointer_v<T> || sizeof(T) <= 4 ? 1 : 2;
template <class T> T take(const uint32_t*& a) {
    if constexpr (std::is_pointer_v<T>) return reinterpret_cast<T>(uintptr_t(*a++));
    else { T v{}; std::memcpy(&v, a, sizeof(T)); a += slots<T>; return v; }
}
template <class R> void give(Regs& r, R v) {
    if constexpr (std::is_pointer_v<R>) r.eax = to_guest(v);
    else if constexpr (sizeof(R) == 8) { const uint64_t w = uint64_t(v); r.eax = uint32_t(w); r.edx = uint32_t(w >> 32); }
    else r.eax = uint32_t(v);
}
template <auto Fn> struct Bind;
template <class R, class... A, R (*Fn)(A...)> struct Bind<Fn> {
    static constexpr uint32_t bytes = 4 * (0 + ... + slots<A>);
    static void run(Call& c) {
        [[maybe_unused]] const uint32_t* a = c.args;
        // Braced init guarantees left-to-right evaluation of take().
        struct Pack { std::tuple<A...> t; } p{std::tuple<A...>{take<A>(a)...}};
        if constexpr (std::is_void_v<R>) std::apply(Fn, p.t);
        else give<R>(c.r, std::apply(Fn, p.t));
    }
};
} // namespace detail

// Binds a native function whose parameters mirror the 32-bit prototype: use uint32_t/int32_t, float/double,
// 64-bit integers, or raw pointers (which receive guest addresses). size_t, long and HANDLE-as-pointer are wrong here.
template <auto Fn> addr stdcall_thunk(const char* name) { return make_thunk(name, &detail::Bind<Fn>::run, detail::Bind<Fn>::bytes); }
template <auto Fn> addr cdecl_thunk(const char* name) { return make_thunk(name, &detail::Bind<Fn>::run, 0); }

// ---- imports ----------------------------------------------------------------------------------------
// Modules register exports by DLL name (case-insensitive, without ".dll") before the image is loaded.
void export_symbol(std::string_view dll, std::string_view name, addr thunk);
void export_ordinal(std::string_view dll, uint32_t ordinal, addr thunk);
addr find_export(std::string_view dll, std::string_view name); // 0 when unknown
bool has_module(std::string_view dll);

// ---- calls into the guest ---------------------------------------------------------------------------
// Only valid on a guest thread. Arguments are pushed right to left; works for stdcall and cdecl.
uint32_t call(addr fn, std::initializer_list<uint32_t> args = {}, const std::source_location& from = std::source_location::current());
uint32_t thiscall(addr fn, uint32_t ecx, std::initializer_list<uint32_t> args = {}, const std::source_location& from = std::source_location::current());

// ---- without the original program -------------------------------------------------------------------
// Instead of load_module(): nothing of the original is in memory, and no 32-bit code runs. Its functions keep their addresses as numbers.
// replace_function() and hook() work as before, call() and thiscall() run the native function behind a number. A number without one ends the
// program with a message that names it and its caller. The original's variables have their places, empty; everything else that is read or
// written there is a fault. patch() does nothing: native code is asked in another way.
bool begin_without_program(std::string& error);
bool start_without_program(addr first_function, uint32_t stack_bytes, std::string& error); // instead of start_main()
bool has_program();                                     // false after begin_without_program()
constexpr uint32_t kMissingFunction = 5;                // exit code
std::string missing_function();                         // the message; empty when none was missing

// ---- COM --------------------------------------------------------------------------------------------
// A guest object whose first word points at a shared vtable built from thunks. Host state hangs off `host`.
struct ComObject { addr vtable; uint32_t refs; uint64_t host; };
static_assert(sizeof(ComObject) == 16);
addr make_vtable(std::span<const addr> methods);
addr make_com_object(addr vtable, void* host);        // refs = 1
template <class T> T* host_of(addr object) { return reinterpret_cast<T*>(ref<ComObject>(object).host); }

// ---- threads ----------------------------------------------------------------------------------------
struct Thread;                                          // one per guest thread
uint32_t create_thread(addr entry, addr param, uint32_t stack_bytes, bool suspended, uint32_t* id); // returns a handle
uint32_t current_thread_id();
uint32_t last_error();
void set_last_error(uint32_t);
bool on_guest_thread();
addr caller_address();                                  // return address of the host call being handled; 0 off guest threads
[[noreturn]] void exit_thread(uint32_t code);

// ---- image and hooks --------------------------------------------------------------------------------
struct Module { std::string name; std::filesystem::path path; addr base = 0; uint32_t size = 0; addr entry = 0; };
// Maps a PE32 file. The main module must land on its preferred base; DLLs are relocated when necessary.
std::optional<Module> load_module(const std::filesystem::path&, bool is_dll, std::string& error);
const Module* find_module(std::string_view name);
addr module_export(const Module&, std::string_view name, uint32_t ordinal = 0);

void patch(addr where, std::span<const uint8_t> expected, std::span<const uint8_t> bytes); // verifies, then writes code
// Replaces a guest function. The handler sees the original entry state (ecx for thiscall; args[0] is the first stack
// argument) and must know the callee's own stack cleanup. Returns an address that runs the unhooked original.
// Hooking the same function again chains: the newest handler runs first. prologue_bytes: whole instructions covering at least 5 bytes, containing no relative jumps or calls.
addr hook(addr function, const char* name, Handler, uint32_t arg_bytes, uint32_t prologue_bytes);
// Replaces a guest function for good, after checking its first bytes (at least 5). Also works where the function begins with a
// relative call. Later hooks on the same function see the replacement as the original. False when it is already hooked.
bool replace_function(addr function, const char* name, std::span<const uint8_t> expected, Handler, uint32_t arg_bytes);
addr entry_of(addr function);    // what runs when it is called: itself, or the last hook or replacement
bool is_hooked(addr function);   // or replaced: its first 5 bytes are a jump, and were checked before
struct CodeChange { addr at; std::vector<uint8_t> bytes; };
// For comparisons: from now on the functions above add their changes to the list instead of making them, because other threads run that
// code. nullptr: they make them again.
void collect_code_changes(std::vector<CodeChange>* to);

// Starts the main module's entry point (after the DLLs' DllMain) on a new guest thread and returns at once.
bool start_main(const Module&, uint32_t stack_bytes, std::string& error);
void request_exit(uint32_t code);                       // guest ExitProcess, or the host asking to stop
bool has_exited(uint32_t* code = nullptr);
bool crashed();                                         // the exit was caused by a fault; details are in the log
// Called once on the faulting thread after the report was logged.
void set_crash_hook(void (*)(const char* report));
std::string describe(addr code);                        // "fastfood2+0x1234" style location
} // namespace pc2::guest
