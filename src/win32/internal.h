#pragma once
#include <optional>
#include <string>
#include <vector>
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

// The functions of the system that native code looks up by name.
void export_files();
void export_text();
void export_window();
audio::Mixer& mixer();      // opens the sound device when it is first used
void shutdown_audio();
void flush_settings();

uint32_t now_ms();          // timeGetTime
void create_critical_section(void* section);
void destroy_critical_section(void* section);
void enter_critical_section(void* section);
void leave_critical_section(void* section);

// The game's window: messages go to the handler on the thread that opened it.
using WindowHandler = void (*)(uint32_t message, uint32_t first, uint32_t second);
uint32_t open_window(WindowHandler);
bool handle_message(uint32_t ms); // the next one, or waits not longer than this; false: the program ends
void close_window();
uint32_t set_pointer(uint32_t id); // of a system cursor, 0: none; returns the one until now
struct Message { uint32_t message, first, second, time; int32_t x, y; };
void post_message(uint32_t message, uint32_t first, uint32_t second);   // any thread
// The oldest one with a number in this range; waits for it not longer than ms. Only for the thread of the window.
bool take_message(Message&, uint32_t ms, uint32_t first = 0, uint32_t last = ~0u, bool remove = true);

// What the game remembers about itself. Reading returns the bytes that there were.
uint32_t read_setting(const char* name, void* to, uint32_t bytes);
void write_setting(const char* name, const void* from, uint32_t bytes);
// The file behind it, by "key.value".
struct SettingValue { uint32_t type; std::vector<uint8_t> bytes; };
std::string setting_name(std::string); // as it is in the file
bool has_key(const std::string& key);
void create_key(const std::string& key);
std::optional<SettingValue> read_value(const std::string& path);
void write_value(const std::string& path, const SettingValue&);

uint16_t wide(uint8_t cp1252);         // letters of code page 1252 and Unicode
int narrow(uint32_t unicode);          // -1: there is none

#define PC2_EXPORT(dll, fn) export_symbol(dll, #fn, stdcall_thunk<fn>(#fn))
} // namespace pc2::win32
