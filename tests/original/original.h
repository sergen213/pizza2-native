#pragma once
// The original program in memory, for tests that compare native functions with it. Its 32-bit code runs directly on the processor, through a code segment
// of its own; every function of Windows that it imports is a thunk (runtime/guest.h) that switches back to 64-bit code. Only tests link this.
#include <array>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include "app/session.h"
#include "runtime/guest.h"

namespace pc2::guest {
void use_original_code();                               // from now on calls run 32-bit code; before the first thread of the game starts
struct Module { std::string name; std::filesystem::path path; addr base = 0; uint32_t size = 0; addr entry = 0; };
// Maps a PE32 file, and does the above. The program must land on its preferred base; DLLs are relocated.
std::optional<Module> load_module(const std::filesystem::path&, bool is_dll, std::string& error);
const Module* find_module(std::string_view name);
addr module_export(const Module&, std::string_view name, uint32_t ordinal = 0);
std::string describe(addr code);                        // "fastfood2+0x1234" style location
addr alloc_code(size_t bytes);
addr caller_address();                                  // return address of the call that a handler works on; 0 when original code did not make it

void patch(addr where, std::span<const uint8_t> expected, std::span<const uint8_t> bytes); // verifies, then writes code
// guest::hook() for functions that the list in code.cpp does not know. prologue_bytes: whole instructions covering at least 5 bytes, containing no
// relative jumps or calls.
addr hook(addr function, const char* name, Handler, uint32_t arg_bytes, uint32_t prologue_bytes);
struct CodeChange { addr at; std::vector<uint8_t> bytes; };
// For comparisons: from now on patches, hooks and replacements are added to the list instead of being made, because other threads run that code.
// nullptr: they are made again.
void collect_code_changes(std::vector<CodeChange>* to);

// An object of COM: its first word points at a shared table of thunks. Host state hangs off `host`.
struct ComObject { addr vtable; uint32_t refs; uint64_t host; };
static_assert(sizeof(ComObject) == 16);
addr make_vtable(std::span<const addr> methods);
addr make_com_object(addr vtable, void* host);          // refs = 1
} // namespace pc2::guest

namespace pc2::original_program {
// app::start_game(), with the user's fastfood2.exe. native_code: put the native functions in the places of its own.
bool start_game(const app::SessionOptions&, bool native_code, win32::Host&, std::string& error);
// Its parts, in the places of app::open_system() with port::begin(), and of port::start().
bool open(const app::SessionOptions&, win32::Host&, std::string& error);
bool start(std::string& error);
} // namespace pc2::original_program
