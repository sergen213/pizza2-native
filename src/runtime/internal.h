#pragma once
#include <csetjmp>
#include "runtime/guest.h"

namespace pc2::guest {
struct NativeCall { const NativeCall* outer; addr function; const char* name; };    // for messages: who called whom
struct Thread {
    uint32_t id = 0;
    addr entry = 0, param = 0;
    addr stack_base = 0;                                        // the arguments of calls lie here, below 4 GiB: handlers pass on addresses of them
    uint32_t stack_size = 0;
    uint32_t exit_code = 0;
    bool is_main = false;
    const char* last_call = "";
    Regs* call = nullptr;                                       // of the handler that runs; null: none does
    const NativeCall* native_call = nullptr;
    jmp_buf* end = nullptr;                                     // of the thread, for exit_thread
    void* signal_stack = nullptr;
    void* original = nullptr;                                   // of OriginalCode
};

constexpr addr kImageBase = 0x00400000;                          // up to kCodeBase: the place of the original program
constexpr addr kCodeBase = 0x08000000, kCodeSize = 0x02000000;   // numbers of thunks; nothing is there
constexpr addr kArenaBase = 0x10000000, kArenaEnd = 0x7f000000;  // heap, stacks
// Parts of the original program that still have their places: its numbers of functions, the tables of its imports and classes, its variables.
constexpr addr kProgramCode = 0x401000, kProgramCodeEnd = 0x55c000, kProgramTables = kProgramCodeEnd, kProgramTablesEnd = 0x55d000,
               kProgramVariables = 0x563000, kProgramVariablesEnd = 0x587000;

struct Thunk { const char* name; Handler handler; uint32_t arg_bytes; };
constexpr uint32_t kMaxThunks = 16384, kThunkBytes = 16;        // numbers of thunks are kThunkBytes apart
constexpr addr thunk_address(uint32_t index) { return kCodeBase + index * kThunkBytes; }
constexpr bool is_thunk(addr a) { return a >= kCodeBase && a < thunk_address(kMaxThunks); }
const Thunk& thunk_at(uint32_t index);
uint32_t thunk_count();

Thread* current();
[[noreturn]] void run_missing(addr function, const NativeCall* outer, const std::source_location& from);
std::string describe_calls(const NativeCall*);
bool begin_fault();                                             // false: another one is being reported already
[[noreturn]] void end_fault(const std::string& report);         // the thread stops here; the host stays alive to show the message and to exit cleanly

// The tests compare native functions with those of the original program, which then is in memory and runs on the same threads. This is where they come
// in, with everything that 32-bit code needs (tests/original). The game itself has nothing of that.
class OriginalCode {
public:
    virtual void write_thunk(uint32_t index) = 0;               // code that calls it
    virtual bool attach(Thread&) = 0;
    virtual void detach(Thread&) = 0;
    virtual uint32_t call(Thread&, addr function, uint32_t ecx, std::initializer_list<uint32_t> args) = 0;
    virtual bool replace(addr function, const char* name, std::span<const uint8_t> expected, addr thunk) = 0;
    virtual addr hook(addr function, addr thunk) = 0;
    virtual addr entry_of(addr function) = 0;
protected:
    ~OriginalCode() = default;
};
extern OriginalCode* g_original;                                // null in the game; set before the first thread starts
} // namespace pc2::guest
