#include "core/log.h"
#include "core/paths.h"
#include "system.h"

namespace pc2::original_program {
namespace { guest::addr g_entry; }

bool open(const app::SessionOptions& o, win32::Host& host, std::string& error) {
    const auto exe = resolve_nocase(o.settings.game_dir, "fastfood2.exe");
    if (!exe) { error = "fastfood2.exe was not found in " + o.settings.game_dir.string(); return false; }
    if (!app::open_system(o, host, error)) return false;
    win32::register_kernel32();
    win32::register_files();
    win32::register_locale();
    win32::register_user32();
    win32::register_misc();
    win32::register_ddraw();
    const auto program = guest::load_module(*exe, false, error);
    if (program) g_entry = program->entry;
    return program.has_value();
}
bool start(std::string& error) {
    change_waiting();
    return guest::start(g_entry, app::kStackBytes, error);
}
bool start_game(const app::SessionOptions& o, bool native_code, win32::Host& host, std::string& error) {
    return open(o, host, error) && app::connect_game(o, native_code, error) && start(error);
}
} // namespace pc2::original_program
