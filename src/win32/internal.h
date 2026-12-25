#pragma once
#include "core/log.h"
#include "runtime/guest.h"
#include "runtime/sync.h"
#include "win32/host.h"

namespace pc2::audio { class Mixer; }
namespace pc2::win32 {
using namespace pc2::guest;
using log::Cat;
extern Options g_options;
extern Host* g_host;

constexpr uint32_t kInvalidHandle = 0xffffffff;
constexpr const char* kGuestDir = "C:\\PizzaConnection2";

void register_kernel32();
void register_files();
void register_locale();
void register_user32();
void register_misc();       // gdi32, advapi32, ole32, winmm, comctl32, comdlg32
void register_ddraw();
addr create_direct_sound(); // new IDirectSound object
audio::Mixer& mixer();      // opens the sound device when it is first used
void shutdown_audio();
void flush_registry();

uint32_t now_ms();          // timeGetTime
void create_critical_section(void* section);
void destroy_critical_section(void* section);
void enter_critical_section(void* section); // for native game code that shares locks with original code
void leave_critical_section(void* section);

// The game's window, for native code: messages go to the handler on the thread that opened it.
using WindowHandler = void (*)(uint32_t message, uint32_t first, uint32_t second);
uint32_t open_window(WindowHandler);
bool handle_message(uint32_t ms); // the next one, or waits not longer than this; false: the program ends
void close_window();
void set_pointer(uint32_t id);    // of a system cursor, 0: none

// What the game remembers about itself, in the file of the registry. Reading returns the bytes that there were.
uint32_t read_setting(const char* name, void* to, uint32_t bytes);
void write_setting(const char* name, const void* from, uint32_t bytes);

#define PC2_EXPORT(dll, fn) export_symbol(dll, #fn, stdcall_thunk<fn>(#fn))
} // namespace pc2::win32
