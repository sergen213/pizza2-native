#pragma once
// The place where the game runs.
//
// Its objects have the layout of the original program: pointers of 4 bytes, variables at fixed addresses. So its memory lies below 4 GiB, and an
// address is a plain number. Its functions are native. Those that others look up, call through an object or hook are known by a number as well: the
// address that they had in the original program.
//
// Handlers run on the thread of the game that made the call. They must not throw, and must not touch SDL video or the Canvas (main thread only).
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <source_location>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>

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
addr alloc_pages(size_t bytes);                       // page granular, zeroed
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

// ---- functions ----------------------------------------------------------------------------------------
// The registers of a call, as the original passes them: ecx is the object, eax/edx are the return value. args points at the first stack argument.
struct Regs { uint32_t eax, ecx, edx, ebx, esi, edi, ebp, esp, eflags, eip; };
struct Call { Regs& r; uint32_t* args; const char* name; };
using Handler = void (*)(Call&);

// A new number for a native function. arg_bytes are those that it takes off the stack itself (0 for cdecl).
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

// Functions of the system and of libraries, by name.
void export_symbol(std::string_view library, std::string_view name, addr thunk);
addr find_export(std::string_view library, std::string_view name); // 0 when unknown

// Puts a native function behind the number of an original one. False when there is one already. expected are the first bytes of the original,
// for the tests that run it.
bool replace_function(addr function, const char* name, std::span<const uint8_t> expected, Handler, uint32_t arg_bytes);
// The handler runs instead of the function behind this number and gets the same registers and arguments. Returns what calls that function.
// Hooking the same number again chains: the newest handler runs first.
addr hook(addr function, const char* name, Handler, uint32_t arg_bytes);
addr entry_of(addr function);                           // what runs when it is called; 0: nothing

// Only valid on a thread of the game. A number without a function ends the program with a message that names it and its caller.
uint32_t call(addr fn, std::initializer_list<uint32_t> args = {}, const std::source_location& from = std::source_location::current());
uint32_t thiscall(addr fn, uint32_t ecx, std::initializer_list<uint32_t> args = {}, const std::source_location& from = std::source_location::current());
constexpr uint32_t kMissingFunction = 5;                // exit code
std::string missing_function();                         // the message; empty when none was missing

// ---- start and end ----------------------------------------------------------------------------------
// The original's variables get their places, empty; everything else that is read or written in the place of its program is a fault.
bool begin(std::string& error);
bool start(addr first_function, uint32_t stack_bytes, std::string& error);  // on a new thread; returns at once
bool has_program();                                     // the original program is in memory: only in tests
void request_exit(uint32_t code);                       // the game ends, or the host asks it to stop
bool has_exited(uint32_t* code = nullptr);
bool crashed();                                         // the exit was caused by a fault; details are in the log
// Called once on the faulting thread after the report was logged.
void set_crash_hook(void (*)(const char* report));

// ---- threads ----------------------------------------------------------------------------------------
struct Thread;                                          // one per thread of the game
uint32_t create_thread(addr entry, addr param, uint32_t stack_bytes, bool suspended, uint32_t* id); // returns a handle
uint32_t current_thread_id();
uint32_t last_error();
void set_last_error(uint32_t);
[[noreturn]] void exit_thread(uint32_t code);
} // namespace pc2::guest
