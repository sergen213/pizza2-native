#include "app/session.h"
#include "core/log.h"
#include "game/game.h"
#include "installer/installer.h"
#include "mirror/mirror.h"
#include "port/films.h"
#include "port/port.h"
#include "runtime/guest.h"
#include "sim/window.h"

namespace fs = std::filesystem;
namespace pc2::app {
bool start_game(const SessionOptions& o, win32::Host& host, std::string& error) {
    if (!guest::init_memory()) { error = "The memory below 4 GiB that the game needs is not available."; return false; }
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

    port::provide_films();
    const auto game = guest::load_module(*exe, false, error);
    if (!game) return false;
    static_assert(installer::kProgramTexts == sim::kPlaceholders);
    auto texts = installer::program_texts(o.paths, o.settings.game_dir);
    if (texts.empty()) { error = "The texts of the game's program cannot be read from " + exe->string() + "."; return false; }
    port::set_placeholders(std::move(texts));
    port::install_host();
    if (o.native_code) port::install();
    game::install_fixes();
    game::install_timing(o.settings);
    game::install_saves(o.settings);
    game::install_scroll(o.settings);
    game::SceneLoader scenes;
    if (o.settings.art == Art::Enhanced) scenes = [](const std::string& name) {
        std::vector<game::SceneArt> out;
        for (mirror::ScenePicture& p : mirror::scene(name)) out.push_back({p.x, p.y, p.w, p.h, std::move(p.pixels)});
        return out;
    };
    game::install_widescreen(o.screen_width, std::move(scenes));
    if (o.settings.art == Art::Enhanced) {
        mirror::Options m;
        m.art_dir = o.art_dir; m.screen_width = o.screen_width; m.screen_height = o.screen_height; m.on_ready = o.picture_ready;
        std::string why;
        if (!mirror::install(m, why)) log::error(log::Cat::Renderer, "restored art is not available: {}", why);
    }
    return guest::start_main(*game, 0x100000, error);
}
} // namespace pc2::app
