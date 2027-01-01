#pragma once
#include <algorithm>
#include <atomic>
#include <cstring>
#include <fstream>
#include <mutex>
#include <sstream>
#include <thread>
#include <unistd.h>
#include "launcher/services.h"

namespace pc2::launcher::test {
namespace fs = std::filesystem;

struct TempDir {
    fs::path path;
    TempDir() { char name[] = "/tmp/pc2-launcher-XXXXXX"; path = mkdtemp(name); }
    ~TempDir() { std::error_code ec; fs::remove_all(path, ec); }
};

inline void put(const fs::path& p, std::string_view text) {
    fs::create_directories(p.parent_path());
    std::ofstream(p, std::ios::binary) << text;
}
inline std::string slurp(const fs::path& p) {
    std::ostringstream out;
    out << std::ifstream(p, std::ios::binary).rdbuf();
    return out.str();
}
inline fs::path script(const fs::path& p, std::string_view body) {
    put(p, "#!/bin/sh\n" + std::string(body));
    fs::permissions(p, fs::perms::owner_all);
    return p;
}

// Bytes with the header fields the launcher reads; the body is filler, not a playable game.
inline std::string save_bytes(std::string_view title, std::string_view player, int day, uint32_t data_version = 0x30, std::string_view body = "x") {
    std::string b(0x114, '\0');
    const auto text = [&](size_t at, std::string_view s) { std::memcpy(b.data() + at, s.data(), s.size()); };
    const auto number = [&](size_t at, auto value) { std::memcpy(b.data() + at, &value, sizeof value); };
    text(0, title);
    text(0x40, player);
    b[0xC0] = 2;
    const uint16_t time[] = {2026, 12, 0, uint16_t(day), 18, 30, 5, 0};
    std::memcpy(b.data() + 0xD8, time, sizeof time);
    number(0xE8, uint32_t(0x11));
    number(0xEC, uint32_t(0x13738317));
    number(0x10C, uint32_t(1));
    number(0x110, data_version);
    return b + std::string(body);
}

// Stands in for pc2_installer.
struct FakeInstaller {
    std::vector<installer::Installation> known, external;
    installer::InstallerInfo info;
    installer::Error import_error = installer::Error::None;
    std::atomic<bool> hold = false;         // import waits here until released or cancelled
    std::atomic<bool> saw_cancel = false, import_running = false;
    std::vector<fs::path> damaged, unsupported, no_exe, incomplete; // incomplete: only a file the game starts without
    fs::path import_root;

    static installer::GameVersion version() { return {"gog-1.004-en-20623", "Pizza Connection 2 1.004 (GOG, English)", "gog", std::string(64, 'a'), true}; }
    static installer::Installation at(const fs::path& dir, bool managed = true) {
        fs::create_directories(dir);
        return {dir.filename(), dir, version(), managed, "2026-12-23T15:20:00Z"};
    }
    static installer::InstallerInfo good_setup(const fs::path& file) {
        installer::InstallerInfo i;
        i.path = file;
        i.file_size = 458'000'000;
        i.is_inno = i.is_pizza2 = true;
        i.title = "Pizza Connection 2";
        i.setup_version = "1.004 (1.006 DE) Hotfix";
        i.languages = {"English"};
        i.required_bytes = 1'000'000;
        return i;
    }

    InstallerApi api() {
        InstallerApi a;
        a.inspect = [this](const fs::path& p) { auto i = info; i.path = p; return i; };
        a.import_gog = [this](const Paths& paths, const fs::path&, const fs::path& root, const installer::ProgressFn& progress, const std::atomic<bool>& cancel) -> installer::Result {
            import_root = root;
            import_running = true;
            progress({installer::Stage::Extract, 0.42, "Resources/iso.pak"});
            while (hold && !cancel) std::this_thread::sleep_for(std::chrono::milliseconds(2));
            saw_cancel = cancel.load();
            import_running = false;
            if (cancel) return {installer::Error::Cancelled, "cancelled", {}};
            if (import_error != installer::Error::None) return {import_error, "innoextract returned 1", {}};
            const auto made = at((root.empty() ? paths.installs() : root) / "gog-1.004-en-20623");
            known.push_back(made);
            return {installer::Error::None, {}, made};
        };
        a.repair = [](const Paths&, const installer::Installation& i, const fs::path&, const installer::ProgressFn&, const std::atomic<bool>&) -> installer::Result { return {installer::Error::None, {}, i}; };
        a.validate = [this](const Paths&, const fs::path& dir, bool) {
            installer::Validation v;
            v.version = version();
            v.checked_files = 312;
            v.version.supported = std::ranges::find(unsupported, dir) == unsupported.end();
            if (std::ranges::find(damaged, dir) != damaged.end())
                v.issues = {{"Resources/main.pak", installer::ValidationIssue::Kind::Damaged, {}}, {"Resources/sound.pak", installer::ValidationIssue::Kind::Missing, {}}};
            if (std::ranges::find(no_exe, dir) != no_exe.end()) {
                v.version = {"unknown", "No fastfood2.exe found", "gog", {}, false};
                v.issues = {{"fastfood2.exe", installer::ValidationIssue::Kind::Missing, {}}};
            }
            if (std::ranges::find(incomplete, dir) != incomplete.end()) v.issues = {{"cs.txt", installer::ValidationIssue::Kind::Missing, {}, false}};
            v.ok = v.issues.empty();
            return v;
        };
        a.list_installations = [this](const Paths&) { return known; };
        a.detect_external = [this] { return external; };
        a.register_directory = [](const Paths&, const fs::path& dir) -> installer::Result {
            if (!fs::is_directory(dir)) return {installer::Error::NotFound, dir, {}};
            return {installer::Error::None, {}, at(dir, false)};
        };
        return a;
    }
};

struct World {
    TempDir temp;
    Paths paths{temp.path / "data", temp.path / "config", temp.path / "cache", temp.path / "state"};
    FakeInstaller installer;
    fs::path binary = temp.path / "bin" / "pizza2-native";
    std::vector<std::string> directory_arguments;
    ArtSource art;
    Services services() { return {paths, installer.api(), binary, directory_arguments, art}; }
    void add_art() { put(paths.data / "art/index.json", "{}"); }
    fs::path install(const std::string& name = "gog-1.004-en-20623") {
        installer.known.push_back(FakeInstaller::at(paths.installs() / name));
        return installer.known.back().game_dir;
    }
};
} // namespace pc2::launcher::test
