// Finding installations made by other launchers. Read-only, and only at places those launchers record or use.
#include "installer/internal.h"
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include "core/log.h"

namespace pc2::installer {
namespace detail {
namespace {
constexpr std::string_view kSteamAppId = "599000";

std::string read_text(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

// Values of `"key" "value"` pairs in Valve's KeyValues text, at any depth. Backslash escapes are resolved.
std::vector<std::string> vdf_values(std::string_view text, std::string_view key) {
    std::vector<std::string> out;
    std::string token, previous;
    bool have_previous = false;
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '{' || text[i] == '}') { have_previous = false; continue; }
        if (text[i] != '"') continue;
        token.clear();
        for (++i; i < text.size() && text[i] != '"'; ++i) {
            if (text[i] == '\\' && i + 1 < text.size()) ++i;
            token += text[i];
        }
        if (have_previous) {
            if (ascii_lower(previous) == key) out.push_back(token);
            have_previous = false;
        } else {
            previous = token;
            have_previous = true;
        }
    }
    return out;
}

struct Search {
    std::vector<fs::path> found;
    void try_directory(const fs::path& dir) {
        if (!dir.is_absolute() || !resolve_nocase(dir, kExeName) || !resolve_nocase(dir, kMainArchive)) return;
        std::error_code ec;
        const fs::path real = fs::canonical(dir, ec);
        if (!ec && !std::ranges::contains(found, real)) found.push_back(real);
    }
    void try_children(const fs::path& dir) {
        std::error_code ec, ignored;
        for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
            if (it->is_directory(ignored)) try_directory(it->path());
    }

    void steam(const fs::path& root) {
        std::vector<fs::path> libraries{root};
        for (const char* file : {"steamapps/libraryfolders.vdf", "config/libraryfolders.vdf"})
            for (auto& p : vdf_values(read_text(root / file), "path")) libraries.emplace_back(std::move(p));
        for (const auto& library : libraries) {
            const auto apps = resolve_nocase(library, "steamapps");
            if (!apps) continue;
            for (const auto& name : vdf_values(read_text(*apps / ("appmanifest_" + std::string(kSteamAppId) + ".acf")), "installdir"))
                if (is_safe_relative(name)) try_directory(*apps / "common" / name);
        }
    }

    // {"installed": [{"appName": "1175067557", "install_path": "/…"}]}
    void heroic(const fs::path& config) {
        const auto j = nlohmann::json::parse(read_text(config / "gog_store/installed.json"), nullptr, false);
        const auto list = j.is_object() ? j.value("installed", nlohmann::json::array()) : j;
        if (!list.is_array()) return;
        for (const auto& game : list) {
            const auto id = game.is_object() ? game.find("appName") : game.end();
            if (id == game.end() || *id != std::string(kGogGameId)) continue;
            if (const auto path = game.find("install_path"); path != game.end() && path->is_string()) try_directory(path->get<std::string>());
        }
    }

    // One YAML file per game; only the "exe:" line matters, so no YAML parser. Relative paths are below "prefix:".
    void lutris(const fs::path& games) {
        std::error_code ec;
        for (fs::directory_iterator it(games, ec), end; !ec && it != end; it.increment(ec)) {
            if (it->path().extension() != ".yml") continue;
            std::ifstream in(it->path());
            std::string line, exe, prefix;
            const auto value = [&](std::string_view key) -> std::string {
                const size_t a = line.find_first_not_of(' ');
                if (a == line.npos || line.compare(a, key.size(), key) != 0) return {};
                std::string v = line.substr(a + key.size());
                v.erase(0, std::min(v.find_first_not_of(' '), v.size()));
                while (!v.empty() && (v.back() == ' ' || v.back() == '\r')) v.pop_back();
                if (v.size() >= 2 && (v[0] == '"' || v[0] == '\'') && v.back() == v[0]) v = v.substr(1, v.size() - 2);
                return v;
            };
            while (std::getline(in, line)) {
                if (auto v = value("exe:"); !v.empty()) exe = v;
                if (auto v = value("prefix:"); !v.empty()) prefix = v;
            }
            fs::path path = exe;
            if (path.is_relative()) path = fs::path(prefix) / path;
            if (ascii_lower(path.filename().native()) == kExeName) try_directory(path.parent_path());
        }
    }

    void minigalaxy(const fs::path& config) {
        const auto j = nlohmann::json::parse(read_text(config / "config.json"), nullptr, false);
        if (!j.is_object()) return;
        if (const auto dir = j.find("install_dir"); dir != j.end() && dir->is_string()) try_children(dir->get<std::string>());
    }
};
} // namespace
} // namespace detail

std::vector<Installation> detect_external() {
    namespace fs = std::filesystem;
    try {
        const Paths paths = Paths::from_environment();
        const char* const h = std::getenv("HOME");
        if (!h || h[0] != '/') return {};
        const fs::path home = h, config = paths.config.parent_path(), data = paths.data.parent_path(), flatpak = home / ".var/app";
        detail::Search s;
        for (const fs::path& root : {data / "Steam", home / ".steam/steam", home / ".steam/root", home / ".steam/debian-installation", flatpak / "com.valvesoftware.Steam/.local/share/Steam", flatpak / "com.valvesoftware.Steam/data/Steam", home / "snap/steam/common/.local/share/Steam"}) s.steam(root);
        for (const fs::path& c : {config / "heroic", flatpak / "com.heroicgameslauncher.hgl/config/heroic"}) s.heroic(c);
        for (const fs::path& l : {data / "lutris/games", config / "lutris/games", flatpak / "net.lutris.Lutris/data/lutris/games", flatpak / "net.lutris.Lutris/config/lutris/games"}) s.lutris(l);
        for (const fs::path& c : {config / "minigalaxy", flatpak / "io.github.sharkwouter.Minigalaxy/config/minigalaxy"}) s.minigalaxy(c);
        // Default directories: GOG's own Linux installers and Minigalaxy, Heroic, Lutris, and GOG inside Wine prefixes.
        for (const fs::path& d : {home / "GOG Games", home / "Games", home / "Games/Heroic", home / ".wine/drive_c/GOG Games", home / ".wine/drive_c/Program Files (x86)/GOG Galaxy/Games"}) s.try_children(d);
        std::vector<Installation> out;
        for (const auto& dir : s.found) out.push_back(detail::describe(paths, dir));
        return out;
    } catch (const std::exception& e) {
        log::error(log::Cat::Installer, "detecting installations: {}", e.what());
        return {};
    }
}
} // namespace pc2::installer
