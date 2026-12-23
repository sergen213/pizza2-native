#include "app/session.h"
#include "core/log.h"
#include "runtime/guest.h"

namespace fs = std::filesystem;
namespace pc2::app {
bool start_game(const SessionOptions& o, win32::Host& host, std::string& error) {
    const auto exe = resolve_nocase(o.settings.game_dir, "fastfood2.exe");
    if (!exe) { error = "fastfood2.exe was not found in " + o.settings.game_dir.string(); return false; }
    std::error_code ec;
    fs::create_directories(o.save_dir, ec);
    if (ec) { error = "cannot create " + o.save_dir.string() + ": " + ec.message(); return false; }

    win32::Options w;
    w.game_dir = o.settings.game_dir;
    w.overlay_dir = o.save_dir;
    w.registry_file = o.paths.config / "registry.ini";
    w.screen_width = o.screen_width; w.screen_height = o.screen_height;
    w.master_volume = o.settings.master_volume; w.music_volume = o.settings.music_volume; w.effects_volume = o.settings.effects_volume;
    w.audio_device = o.settings.audio_device;
    win32::install(w, host);

    // The movie decoder is the user's own binkw32.dll, run the same way as the game.
    if (const auto bink = resolve_nocase(o.settings.game_dir, "binkw32.dll"); !bink || !guest::load_module(*bink, true, error)) {
        if (error.empty()) error = "binkw32.dll is missing";
        return false;
    }
    const auto game = guest::load_module(*exe, false, error);
    if (!game) return false;
    return guest::start_main(*game, 0x100000, error);
}
} // namespace pc2::app
