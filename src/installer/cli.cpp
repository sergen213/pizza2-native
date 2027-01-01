#include "installer/cli.h"
#include <algorithm>
#include <atomic>
#include <csignal>
#include <cstdio>
#include <format>
#include <iostream>
#include <print>
#include <unistd.h>
#include "core/config.h"
#include "installer/art_pack.h"
#include "installer/internal.h"

namespace pc2::installer {
namespace {
std::atomic<bool> g_cancel{false};
static_assert(std::atomic<bool>::is_always_lock_free, "set from a signal handler");

class CancelOnSignal {
public:
    CancelOnSignal() {
        g_cancel = false;
        struct sigaction a{};
        a.sa_handler = [](int) { g_cancel = true; };
        ::sigaction(SIGINT, &a, &old_int_);
        ::sigaction(SIGTERM, &a, &old_term_);
    }
    ~CancelOnSignal() {
        ::sigaction(SIGINT, &old_int_, nullptr);
        ::sigaction(SIGTERM, &old_term_, nullptr);
    }
private:
    struct sigaction old_int_{}, old_term_{};
};

// One line that rewrites itself on a terminal; a line every 10 % otherwise.
class ProgressPrinter {
public:
    void operator()(const Progress& p) {
        static constexpr const char* kNames[] = {"Reading", "Checking free space", "Extracting", "Verifying", "Finishing", "Done"};
        const int percent = int(p.fraction * 100);
        if (p.stage == stage_ && percent / step_ == percent_ / step_) return;
        const bool new_stage = p.stage != stage_;
        stage_ = p.stage;
        percent_ = percent;
        if (tty_) std::print(stderr, "{}\r\x1b[K{:<20}{:3}%  {}", new_stage && open_ ? "\n" : "", kNames[int(p.stage)], p.stage == Stage::Done ? 100 : percent, p.current_file);
        else if (p.stage != Stage::Done) std::println(stderr, "{} {}%", kNames[int(p.stage)], percent);
        std::fflush(stderr);
        open_ = true;
    }
    void finish() { if (tty_ && open_) std::println(stderr, ""); open_ = false; }
private:
    const bool tty_ = ::isatty(STDERR_FILENO) == 1;
    const int step_ = tty_ ? 1 : 10;
    std::optional<Stage> stage_;
    int percent_ = 0;
    bool open_ = false;
};

int exit_code(Error e) {
    switch (e) {
    case Error::None: return int(ExitCode::Ok);
    case Error::NotFound: return int(ExitCode::NotFound);
    case Error::NotInno: case Error::NotPizza2: case Error::MissingBin: case Error::InvalidData: return int(ExitCode::BadInstaller);
    case Error::NoSpace: return int(ExitCode::NoSpace);
    case Error::Cancelled: return int(ExitCode::Cancelled);
    case Error::AlreadyImported: return int(ExitCode::AlreadyImported);
    case Error::ExtractFailed: case Error::GameRunning: case Error::Busy: case Error::Io: break;
    }
    return int(ExitCode::Failed);
}

int usage(std::string_view problem) {
    std::println(stderr, "{}\n"
        "Installation commands:\n"
        "  --import-gog SETUP.exe [--game-dir PARENT]\n"
        "  --validate-assets | --verify-installation  [--game-dir DIR]\n"
        "  --repair-installation [SETUP.exe]          [--game-dir DIR]\n"
        "  --list-installations\n"
        "  --install-art FILE.tar\n"
        "  --data-dir DIR   use DIR instead of $XDG_DATA_HOME/pizza2-native\n"
        "  --config-dir DIR   use DIR instead of $XDG_CONFIG_HOME/pizza2-native", problem);
    return int(ExitCode::Usage);
}

void print_installation(const Installation& i, std::string_view kind) {
    std::println("{}\n  version:   {}{}\n  directory: {}\n  kind:      {}{}", i.id, i.version.label, i.version.supported ? "" : " [not supported]", i.game_dir.string(), kind,
        i.imported_at.empty() ? "" : ", imported " + i.imported_at);
}

bool agrees(const std::string& question) {
    if (::isatty(STDIN_FILENO) != 1) return false;
    std::print(stderr, "{}\nReplace them? [y/N] ", question);
    std::string answer;
    std::getline(std::cin, answer);
    return answer == "y" || answer == "Y" || answer == "yes";
}

int finish(const Result& r) {
    if (!r) std::println(stderr, "Error: {}", r.message);
    else if (!r.message.empty()) std::println("{}", r.message);
    return exit_code(r.error);
}
} // namespace

std::optional<int> run_cli(std::span<const std::string> args, Paths paths) {
    enum class Command { None, Import, Validate, Verify, Repair, List, InstallArt } command = Command::None;
    std::string setup, art, game_dir, problem;
    const auto choose = [&](Command c) {
        if (command != Command::None) problem = "Only one installation command can be given.";
        command = c;
    };
    for (size_t i = 0; i < args.size(); ++i) {
        const size_t eq = args[i].starts_with("--") ? args[i].find('=') : std::string::npos;
        const std::string name = args[i].substr(0, eq);
        const auto value = [&](std::string& out, bool required) {
            if (eq != std::string::npos) out = args[i].substr(eq + 1);
            else if (i + 1 < args.size() && !args[i + 1].starts_with("--")) out = args[++i];
            if (required && out.empty()) problem = name + " needs a value.";
        };
        if (name == "--import-gog") { choose(Command::Import); value(setup, true); }
        else if (name == "--repair-installation") { choose(Command::Repair); value(setup, false); }
        else if (name == "--validate-assets") choose(Command::Validate);
        else if (name == "--verify-installation") choose(Command::Verify);
        else if (name == "--list-installations") choose(Command::List);
        else if (name == "--install-art") { choose(Command::InstallArt); value(art, true); }
        else if (name == "--game-dir") value(game_dir, true);
        else if (name == "--data-dir") {
            std::string dir;
            value(dir, true);
            if (!dir.empty()) paths.data = std::filesystem::absolute(dir);
        } else if (name == "--config-dir") {
            std::string dir;
            value(dir, true);
            if (!dir.empty()) paths.config = std::filesystem::absolute(dir);
        } else if (problem.empty()) problem = "Unknown option: " + args[i];
    }
    if (command == Command::None) return std::nullopt;
    if (!problem.empty()) return usage(problem);

    const CancelOnSignal signals;
    ProgressPrinter printer;
    const ProgressFn progress = [&](const Progress& p) { printer(p); };
    try {
        remove_stale_staging(paths);
        if (command == Command::InstallArt) {
            const ArtWork work(paths);
            Result r = install_art(work, paths, art, false, progress, g_cancel);
            printer.finish();
            if (r.error == Error::AlreadyImported && agrees(r.message)) {
                r = install_art(work, paths, art, true, progress, g_cancel);
                printer.finish();
            }
            if (r) std::println("The enhanced pictures are installed. Turn them on in the launcher, or start the game with --art enhanced.");
            return finish(r);
        }
        if (command == Command::Import) {
            const Result r = import_gog(paths, setup, game_dir, progress, g_cancel);
            printer.finish();
            if (r.installation) print_installation(*r.installation, "imported");
            if (r) {
                Settings settings = Settings::load(paths.config_file());
                std::error_code ec;
                if (settings.game_dir.empty() || !std::filesystem::exists(settings.game_dir, ec)) {
                    settings.game_dir = r.installation->game_dir;
                    if (!settings.save(paths.config_file())) std::println(stderr, "Warning: {} could not be written.", paths.config_file().string());
                }
            }
            return finish(r);
        }

        const auto installations = list_installations(paths);
        if (command == Command::List) {
            for (const auto& i : installations) print_installation(i, i.managed ? "imported" : "used in place");
            size_t shown = installations.size();
            for (const auto& i : detect_external())
                if (!std::ranges::contains(installations, i.game_dir, &Installation::game_dir)) { print_installation(i, "detected, not registered"); ++shown; }
            if (shown == 0) std::println("No installations. Import one with --import-gog SETUP.exe");
            return int(ExitCode::Ok);
        }

        std::optional<Installation> target;
        std::error_code ec;
        if (game_dir.empty()) {
            const auto configured = Settings::load(paths.config_file()).game_dir;
            if (!configured.empty() && std::filesystem::is_directory(configured, ec)) target = detail::describe(paths, configured);
            else if (!installations.empty()) target = installations.front();
        } else if (std::filesystem::is_directory(game_dir, ec)) target = detail::describe(paths, game_dir);
        if (!target) {
            std::println(stderr, "Error: {}", game_dir.empty() ? "No installation found. Import one with --import-gog SETUP.exe" : std::format("\"{}\" is not a directory.", game_dir));
            return int(ExitCode::NotFound);
        }

        if (command == Command::Repair) {
            if (setup.empty()) {
                if (const auto m = detail::load_manifest(target->game_dir)) setup = m->installer_path;
                if (target->managed && (setup.empty() || !std::filesystem::exists(setup, ec))) return usage("The installer this game was imported from is gone; name it: --repair-installation SETUP.exe");
            }
            const Result r = repair(paths, *target, setup, progress, g_cancel);
            printer.finish();
            return finish(r);
        }

        const Validation v = detail::validate(paths, target->game_dir, command == Command::Verify, progress, &g_cancel);
        printer.finish();
        if (g_cancel) { std::println(stderr, "Cancelled."); return int(ExitCode::Cancelled); }
        std::println("{}\n{}", target->game_dir.string(), v.version.label);
        for (const auto& i : v.issues) std::println("  {}: {}", i.file, i.detail);
        std::println("{} file(s) checked, {} problem(s).", v.checked_files, v.issues.size());
        if (!v.ok) return int(ExitCode::Invalid);
        if (command == Command::Verify && !v.version.supported) { std::println("This version of the game is not supported."); return int(ExitCode::Unsupported); }
        return int(ExitCode::Ok);
    } catch (const std::exception& e) {
        printer.finish();
        std::println(stderr, "Error: {}", e.what());
        return int(ExitCode::Failed);
    }
}
} // namespace pc2::installer
