#include "app/options.h"
#include "core/log.h"
#include <charconv>
#include <cstring>

namespace pc2::app {
const char* const kHelp = R"(pizza2-native: plays your own copy of Pizza Connection 2 on Linux

Start
  --launcher                    open the launcher
  --skip-launcher               start the game directly
  --game-dir DIR                use this installation
  --data-dir DIR                imported games, saves and art packs (default $XDG_DATA_HOME/pizza2-native)
  --save-dir DIR                saved games
  --config-dir DIR              settings (default $XDG_CONFIG_HOME/pizza2-native)
  --classic | --enhanced        original look, or widescreen and restored art
  --safe-mode                   OpenGL, windowed, original look; ignores the display settings

Display
  --renderer auto|vulkan|opengl
  --resolution WxH              window size
  --display N
  --windowed | --borderless | --fullscreen
  --vsync on|off
  --fps-limit N                 0 = no limit
  --aspect original|wide
  --filter nearest|smooth|integer
  --art original|enhanced

Language model as opponent (docs/llm-opponent.md)
  --llm [ADDRESS]               let a model play the computer players, for example --llm 192.168.1.5:11434
  --llm claude|codex            the same with a program that you have installed and logged in to; it uses up your plan
  --llm-command "PROGRAM ..."   the same with any program: question on its input, JSON on its output
  --no-llm                      the game plays them, whatever the settings say
  --llm-model NAME              default: the first model of the server, a small one of the program
  --llm-context TOKENS          most tokens of one conversation; default: automatic
  --llm-thinking LEVEL          none, low, medium, high or what the server offers; default: as the server likes
  --llm-players all|1,3         which computer players, 1 to 5
  --llm-log                     write requests and answers to llm.log beside the log file
  --test-llm [ADDRESS|claude|codex]  test the connection and the model, without the game

Installation
  --import-gog SETUP.exe        import the GOG offline installer
  --list-installations
  --validate-assets             quick check of the game files
  --verify-installation         full check with checksums
  --repair-installation [SETUP] restore damaged files
  --install-art FILE.tar        install the enhanced pictures from a file

Diagnostics
  --self-test                   check this computer and the installation
  --self-test-json FILE         also write the results as JSON
   --benchmark [SECONDS]         measure presentation in a running city (requires a display)
  --diagnostics                 print a report
  --export-diagnostics FILE     write a report without personal or game data
  --debug | --log-level trace|debug|info|warn|error
  --script FILE [--output DIR] [--headless]   replay recorded input
  --version | --help
)";

CommandLine parse(int argc, char** argv, Paths& paths, Settings& s) {
    CommandLine c;
    std::vector<std::string> args(argv + 1, argv + argc);
    const auto value = [&](size_t& i) -> std::string {
        if (i + 1 < args.size()) return args[++i];
        c.error = args[i] + " needs a value";
        return {};
    };
    const auto number = [&](const std::string& t, int& out) {
        const auto [p, ec] = std::from_chars(t.data(), t.data() + t.size(), out);
        if (ec != std::errc{} || p != t.data() + t.size()) c.error = "not a number: " + t;
    };
    // Directories first, because they decide which configuration file is read.
    for (size_t i = 0; i < args.size(); ++i) {
        if (args[i] == "--config-dir") paths.config = value(i);
        else if (args[i] == "--data-dir") paths.data = value(i);
    }
    s = Settings::load(paths.config_file());
    log::set_level(s.log_level);

    constexpr std::string_view installer_commands[] = {"--import-gog", "--list-installations", "--validate-assets", "--verify-installation", "--repair-installation", "--install-art"};
    for (const auto& a : args)
        for (const auto k : installer_commands)
            if (a == k) { c.installer_args = args; return c; }

    std::string model;                          // of whoever is chosen, also when that comes later
    for (size_t i = 0; i < args.size() && c.error.empty(); ++i) {
        const std::string& a = args[i];
        if (a == "--config-dir" || a == "--data-dir") ++i;
        else if (a == "--help" || a == "-h") c.help = true;
        else if (a == "--version") c.version = true;
        else if (a == "--launcher") c.launcher = true;
        else if (a == "--skip-launcher") c.launcher = false;
        else if (a == "--game-dir") s.game_dir = value(i);
        else if (a == "--save-dir") s.save_dir = value(i);
        else if (a == "--classic") s.apply_classic();
        else if (a == "--enhanced") s.apply_enhanced();
        else if (a == "--safe-mode") c.safe_mode = true;
        else if (a == "--renderer") {
            const auto v = value(i);
            if (v == "auto") s.renderer = Backend::Auto; else if (v == "vulkan") s.renderer = Backend::Vulkan; else if (v == "opengl") s.renderer = Backend::OpenGL;
            else c.error = "unknown renderer: " + v;
        } else if (a == "--resolution") {
            const auto v = value(i);
            const auto x = v.find('x');
            if (x == v.npos) c.error = "resolution must look like 1920x1080";
            else { number(v.substr(0, x), s.width); number(v.substr(x + 1), s.height); }
        } else if (a == "--display") number(value(i), s.display);
        else if (a == "--windowed") s.window_mode = WindowMode::Windowed;
        else if (a == "--borderless") s.window_mode = WindowMode::Borderless;
        else if (a == "--fullscreen") s.window_mode = WindowMode::Fullscreen;
        else if (a == "--vsync") {
            const auto v = value(i);
            if (v == "on" || v == "off") s.vsync = v == "on"; else c.error = "--vsync takes on or off";
        } else if (a == "--fps-limit") number(value(i), s.fps_limit);
        else if (a == "--aspect") { const auto v = value(i); if (v == "original") s.aspect = Aspect::Original; else if (v == "wide") s.aspect = Aspect::Wide; else c.error = "unknown aspect: " + v; }
        else if (a == "--filter") { const auto v = value(i); if (v == "nearest") s.filter = Filter::Nearest; else if (v == "smooth") s.filter = Filter::Smooth; else if (v == "integer") s.filter = Filter::Integer; else c.error = "unknown filter: " + v; }
        else if (a == "--art") { const auto v = value(i); if (v == "original") s.art = Art::Original; else if (v == "enhanced") s.art = Art::Enhanced; else c.error = "unknown art: " + v; }
        else if (a == "--self-test") c.self_test = true;
        else if (a == "--self-test-json") { c.self_test = true; c.self_test_json = value(i); }
        else if (a == "--benchmark") { c.benchmark = true; if (i + 1 < args.size() && !args[i + 1].starts_with("--")) number(value(i), c.benchmark_seconds); }
        else if (a == "--llm" || a == "--test-llm") {
            (a == "--llm" ? s.llm : c.test_llm) = true;
            if (i + 1 < args.size() && !args[i + 1].starts_with("--")) {
                const std::string who = value(i);
                s.llm_partner = who == "claude" || who == "codex" ? who : "server";
                if (s.llm_partner == "server") s.llm_address = who;
            }
        } else if (a == "--no-llm") s.llm = false;
        else if (a == "--llm-command") { s.llm_partner = "command"; s.llm_command = value(i); }
        else if (a == "--llm-context") number(value(i), s.llm_context);
        else if (a == "--llm-model") model = value(i);
        else if (a == "--llm-thinking") s.llm_thinking = value(i);
        else if (a == "--llm-players") s.llm_players = value(i);
        else if (a == "--llm-log") s.llm_log = true;
        else if (a == "--diagnostics") c.diagnostics = true;
        else if (a == "--export-diagnostics") c.export_diagnostics = value(i);
        else if (a == "--debug") { s.log_level = "debug"; s.overlay = true; }
        else if (a == "--log-level") s.log_level = value(i);
        else if (a == "--script") c.script = value(i);
        else if (a == "--output") c.output_dir = value(i);
        else if (a == "--headless") c.headless = true;
        else c.error = "unknown option: " + a;
    }
    if (!model.empty()) (s.llm_partner == "claude" ? s.llm_claude_model : s.llm_partner == "codex" ? s.llm_codex_model : s.llm_model) = model;
    if (!log::set_level(s.log_level)) c.error = "unknown log level: " + s.log_level;
     if (c.error.empty() && c.headless && c.benchmark) c.error = "--benchmark requires a display; remove --headless";
    if (c.safe_mode) {
        s.apply_classic();
        s.renderer = Backend::OpenGL; s.window_mode = WindowMode::Windowed; s.width = 800; s.height = 600;
        s.vsync = true; s.fps_limit = 60; s.controller = false; s.edge_scroll = false;
    }
    return c;
}
} // namespace pc2::app
