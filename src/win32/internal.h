#pragma once
#include "core/log.h"
#include "runtime/guest.h"
#include "runtime/sync.h"
#include "win32/host.h"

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
void shutdown_audio();
void flush_registry();

uint32_t now_ms();          // timeGetTime
bool async_key(uint32_t vk);

#define PC2_EXPORT(dll, fn) export_symbol(dll, #fn, stdcall_thunk<fn>(#fn))
} // namespace pc2::win32
