#pragma once
#include <csetjmp>
#include <vector>
#include "runtime/guest.h"
#include <ucontext.h>

namespace pc2::guest {
// Layout shared with switch.S.
struct Thread {
    uint64_t host_rsp = 0;      // 0   host stack to use when the guest calls out
    uint64_t host_fs = 0;       // 8   glibc's FS base
    uint64_t teb = 0;           // 16  guest FS base
    uint16_t host_cw = 0x37f;   // 24
    uint16_t guest_cw = 0x27f;  // 26  Windows starts threads with 53-bit x87 precision
    uint32_t selector = 0;      // 28  LDT selector for the TEB
    uint64_t base_rsp = 0;      // 32  host_rsp of the outermost entry, for exit_thread
    uint32_t id = 0;
    addr entry = 0, param = 0;
    addr stack_base = 0;
    uint32_t stack_size = 0;
    uint32_t exit_code = 0;
    bool is_main = false;
    const char* last_call = "";
    void* altstack = nullptr;
    const struct NativeCall* native_call = nullptr;             // these two only without the original program
    jmp_buf* end = nullptr;                                     // of the thread, for exit_thread
};
static_assert(offsetof(Thread, base_rsp) == 32 && offsetof(Thread, selector) == 28);

extern "C" {
void pc2_enter(Thread*, Regs*);          // runs the guest at r->eip until it reaches the return stub
[[noreturn]] void pc2_abandon(Thread*);  // unwinds straight to the outermost pc2_enter
void pc2_thunk_entry();
void pc2_leave_entry();
uint32_t pc2_dispatch(Thread*, Regs*, uint32_t index);
extern uint32_t pc2_has_fsgsbase;
}

constexpr addr kImageBase = 0x00400000;                          // up to kCodeBase: reserved for the main executable
constexpr addr kCodeBase = 0x08000000, kCodeSize = 0x02000000;   // thunks, hook trampolines
constexpr addr kArenaBase = 0x10000000, kArenaEnd = 0x7f000000;  // heap, stacks, TEBs, relocated DLLs
// Parts of the original program that have a place without it, too: its numbers of functions, the tables of its imports and classes, its variables.
constexpr addr kProgramCode = 0x401000, kProgramCodeEnd = 0x55c000, kProgramTables = kProgramCodeEnd, kProgramTablesEnd = 0x55d000,
               kProgramVariables = 0x563000, kProgramVariablesEnd = 0x587000;
constexpr uint32_t kTebThread = 0xf70;                           // TEB slot holding the Thread*

constexpr uint32_t kRegsRoom = 48;                               // a thread's Regs lie this far below its host_rsp

struct Thunk { const char* name; Handler handler; uint32_t arg_bytes; };
const Thunk& thunk_at(addr thunk);                              // that make_thunk() returned
uint32_t spawn(addr entry, addr param, uint32_t stack, bool suspended, uint32_t* id, bool is_main, std::vector<std::pair<addr, addr>> dlls);

// native.cpp
struct NativeCall { const NativeCall* outer; addr function; const char* name; };
std::string describe_calls(const NativeCall*);
addr native_function(addr function);                            // its thunk, or 0
addr set_native_function(addr function, addr thunk);            // returns what was there: a thunk that ends the program if it was nothing
uint32_t call_native(addr function, uint32_t ecx, std::initializer_list<uint32_t> args, const std::source_location& from);

addr alloc_code(size_t bytes);
addr return_stub();
void init_thunks();
Thread* current();
void install_signal_handlers();
void setup_altstack(Thread*);
} // namespace pc2::guest
