#include "app/diagnostics.h"
#include "app/display.h"
#include "app/options.h"
#include "app/script.h"
#include "app/session.h"
#include "core/log.h"
#include "game/game.h"
#include "installer/art_pack.h"
#include "installer/cli.h"
#include "installer/installer.h"
#include "llm/check.h"
#include "llm/llm_mind.h"
#include "runtime/guest.h"
#include "version.h"
#include <SDL3/SDL.h>
#include <csignal>
#include <iostream>
#include <fstream>
#include <sys/file.h>
#include <fcntl.h>
#include <thread>
#include <unistd.h>

namespace fs = std::filesystem;
using namespace pc2;
namespace {
fs::path sibling(const char* name) { std::error_code ec; return fs::read_symlink("/proc/self/exe", ec).parent_path() / name; }

int run_launcher(const std::vector<std::string>& args) {
    const fs::path p = sibling("pizza2-launcher");
    if (!fs::exists(p)) return -1;
    std::vector<char*> argv{const_cast<char*>(p.c_str())};
    for (const auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);
    execv(p.c_str(), argv.data());
    return -1;
}
int fail(const std::string& message, bool window) {
    log::error(log::Cat::App, "{}", message);
    if (window) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Pizza Connection 2", message.c_str(), nullptr);
    return 1;
}
struct NullHost final : win32::Host {
    app::FrameStore frames;
    void present(const win32::Frame& f) override { frames.store(f.pixels, f.width, f.height, f.pitch); }
    void set_cursor(uint32_t) override {}
    void warp_mouse(int x, int y) override { app::script_pointer_warped(x, y); }
    int message_box(std::string_view t, std::string_view, uint32_t) override { log::warn(log::Cat::App, "message box: {}", t); return 1; }
};
// Reaches a running free game without a reference path file; used by the benchmark.
constexpr const char* kBenchmarkScript = "wait_films\nwait_screen 21\nwait 600\nclick 698 68\nwait 800\nclick 698 571\nwait 1000\nclick 698 571\nwait_game\nwait 1500\nmark ready\n";
std::string g_crash;
std::vector<std::string> rival_lines(const llm::Status& s) {
    std::vector<std::string> out;
    if (s.thinking) out.push_back(std::format("rivals: {} thinks, {:.0f} s", s.player, s.seconds));
    else if (s.rest) out.push_back(std::format("rivals: no answer, next try in {} s", s.rest));
    else out.push_back(s.answers ? "rivals: connected" : "rivals: not asked yet");
    out.back() += std::format(", {} requests", s.requests);
    if (!s.last_move.empty()) out.push_back("last: " + s.last_move);
    if (!s.error.empty()) out.push_back("error: " + s.error);
    return out;
}
} // namespace

int main(int argc, char** argv) {
    guest::init_memory(); // a failure is reported when the game or the self-test needs it
    Paths paths = Paths::from_environment();
    Settings settings;
    app::CommandLine cl = app::parse(argc, argv, paths, settings);
    if (!cl.installer_args.empty()) return installer::run_cli(cl.installer_args, paths).value_or(2);
    if (!cl.error.empty()) { std::cerr << cl.error << "\nTry --help.\n"; return 2; }
    if (cl.help) { std::cout << app::kHelp; return 0; }
    if (cl.version) { std::cout << "pizza2-native " PC2_VERSION "\n"; return 0; }
    // The launcher reads the same directories; everything else it takes from the configuration file.
    std::vector<std::string> dirs;
    for (int i = 1; i + 1 < argc; ++i)
        if (const std::string_view a = argv[i]; a == "--config-dir" || a == "--data-dir") { dirs.emplace_back(a); dirs.emplace_back(argv[i + 1]); }
    if (cl.launcher) { dirs.insert(dirs.begin(), "--launcher"); run_launcher(dirs); return fail("The launcher is not installed next to pizza2-native.", true); }

    if (settings.game_dir.empty())
        for (const auto& i : installer::list_installations(paths)) if (i.version.supported) { settings.game_dir = i.game_dir; break; }
    if (cl.self_test) return app::self_test(settings, paths, cl.self_test_json);
    if (cl.diagnostics || !cl.export_diagnostics.empty()) {
        const std::string r = app::report(settings, paths);
        if (cl.export_diagnostics.empty()) { std::cout << r; return 0; }
        std::ofstream out(cl.export_diagnostics);
        out << r;
        out.flush();
        return out ? 0 : fail("cannot write " + cl.export_diagnostics.string(), false);
    }
    if (cl.test_llm) return llm::print_check(llm::config_from(settings, paths));
    log::open_file(paths.log_file());
    log::info(log::Cat::App, "pizza2-native {}", PC2_VERSION);
    installer::remove_stale_staging(paths);

    if (settings.game_dir.empty()) {
        run_launcher(dirs); // opens the import wizard; does not return when it exists
        return fail("No installation of Pizza Connection 2 was found. Import the GOG installer with the launcher or --import-gog.", !cl.headless);
    }
    const auto version = installer::identify(settings.game_dir);
    if (!version.supported) return fail("This version of the game is not supported: " + version.label + "\n" + settings.game_dir.string(), !cl.headless);

    app::SessionOptions o;
    o.settings = settings; o.paths = paths;
    o.save_dir = settings.save_dir.empty() ? paths.saves() : settings.save_dir;
    // Bundled art lives beside the program; a pack in the data directory wins.
    if (const fs::path beside = sibling("../share/pizza2-native/art"); installer::use_art(paths)) o.art_dir = paths.data / "art";
    else if (fs::exists(beside / "index.json")) o.art_dir = beside;
    std::error_code ec;
    const fs::path saves = fs::weakly_canonical(o.save_dir, ec), original = fs::weakly_canonical(settings.game_dir, ec);
    if (std::ranges::mismatch(original, saves).in1 == original.end())
        return fail("The save folder must not be the folder of the original game, which is never changed.\nTo use old saves, import them in the launcher.\n" + o.save_dir.string(), !cl.headless);
    // Two running games would overwrite each other's saves.
    fs::create_directories(o.save_dir, ec);
    if (!fs::is_directory(o.save_dir, ec) || access(o.save_dir.c_str(), W_OK) != 0)
        return fail("The save folder cannot be written: " + o.save_dir.string(), !cl.headless);
    const int lock = open((o.save_dir / ".lock").c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0644);
    if (lock >= 0 && flock(lock, LOCK_EX | LOCK_NB) != 0) return fail("The game is already running with this save directory.", !cl.headless);

    std::signal(SIGTERM, [](int) { guest::request_exit(0); });
    std::signal(SIGINT, [](int) { guest::request_exit(0); });
    guest::set_crash_hook([](const char* r) { g_crash = r; });

    std::string error;
    std::unique_ptr<app::Display> display;
    std::unique_ptr<NullHost> null_host;
    win32::Host* host;
    if (cl.headless) {
        null_host = std::make_unique<NullHost>();
        host = null_host.get();
        o.screen_width = game::logical_width(settings, settings.width ? settings.width : 800, settings.height ? settings.height : 600);
    } else {
        display = std::make_unique<app::Display>(settings, paths);
        if (!display->open(error)) return fail("The window could not be opened.\n" + error, true);
        host = display.get();
        o.screen_width = game::logical_width(settings, display->window_width(), display->window_height());
        if (settings.art == Art::Enhanced && fs::exists(o.art_dir / "backdrop.png")) display->set_backdrop(o.art_dir / "backdrop.png");
        o.picture_ready = [d = display.get()] { d->wake(); };
    }
    const auto say = [d = display.get()](const std::string& who, const std::string& text) {
        log::info(log::Cat::Simulation, "{}: {}", who, text);
        if (who.empty()) { if (d) d->show_remark(text); return; }
        static std::atomic<std::chrono::steady_clock::time_point> next{};   // some models talk with every move
        const auto now = std::chrono::steady_clock::now();
        if (!d || now < next.load()) return;
        next = now + std::chrono::seconds(30);
        d->show_remark(who + ": " + text);
    };
    std::unique_ptr<llm::LlmMind> mind = llm::make_mind(settings, paths, say);
    sim::set_rival_mind(mind.get());
    if (mind && display) display->set_overlay_lines([m = mind.get()] { return rival_lines(m->status()); });
    if (!app::start_game(o, *host, error)) return fail("The game could not be started.\n" + error, !cl.headless);

    app::FrameStore& frames = display ? display->frames() : null_host->frames;
    std::thread script;
    std::atomic<bool> script_ok{true}, bench_ready{false}, script_done{false};
    if (cl.benchmark) {
        const fs::path f = paths.cache / "benchmark.txt";
        fs::create_directories(paths.cache);
        std::ofstream(f) << kBenchmarkScript;
        script = std::thread([&, f] { if (!app::run_script(f, paths.cache, frames, {}).ok) guest::request_exit(1); bench_ready = true; });
    } else if (!cl.script.empty()) {
        script = std::thread([&] {
            app::ScriptWindow window;
            if (display) window = {.save = [&](const fs::path& p) { return display->save_window(p); }, .measure = [&](std::chrono::milliseconds time, bool moves) { return display->measure(time, moves); },
                                   .point = [&](int x, int y) { display->push_pointer(x, y); }};
            const auto r = app::run_script(cl.script, cl.output_dir.empty() ? fs::path(".") : cl.output_dir, frames, window);
            if (!r.ok) { log::error(log::Cat::App, "script: {}", r.error); script_ok = false; guest::request_exit(1); }
            script_done = true;
        });
    }
    int result = 0;
    if (cl.benchmark && display) {
        display->run([&] { return !guest::has_exited() && !bench_ready; });
        display->take_stats();
        const uint64_t before = frames.stored();
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(cl.benchmark_seconds);
        display->run([&] { return !guest::has_exited() && std::chrono::steady_clock::now() < end; }, true);
        result = app::print_benchmark(display->take_stats(), display->renderer_name(), display->window_width(), display->window_height(), frames.stored() - before);
        guest::request_exit(0);
    } else if (display) display->run([] { return !guest::has_exited(); });
    else while (!guest::has_exited()) std::this_thread::sleep_for(std::chrono::milliseconds(20));

    uint32_t code = 0;
    guest::has_exited(&code);
    if (script.joinable()) script.join();
    if (mind) mind->stop();
    if (guest::crashed()) {
        // The report is written after the exit flag; give the faulting thread a moment.
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        fail("The game stopped because of an internal error. Your last save is untouched.\n\nLog: " + paths.log_file().string(), !cl.headless && cl.script.empty() && !cl.benchmark);
        result = 1;
    } else if (const std::string missing = guest::missing_function(); !missing.empty()) {
        fail(missing, !cl.headless && cl.script.empty() && !cl.benchmark);
        result = 1;
    } else if (code != 0 && cl.script.empty() && !cl.benchmark) {
        fail("The game stopped unexpectedly (code " + std::to_string(code) + ").\n\nLog: " + paths.log_file().string(), !cl.headless);
        result = 1;
    }
    log::info(log::Cat::App, "game ended with code {} after {} pictures ({} different)", code, frames.stored(), frames.changed());
    win32::shutdown();
    if (display) display->close();
    display.release();                                // guest and mirror threads may still call it until the process ends
    mind.release();                                   // the same
    if (!script_ok) result = 1;
    // Guest threads may still be blocked in host calls; leave without running destructors under them.
    std::cout.flush();
    _exit(result);
}
