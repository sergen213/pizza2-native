#include "core/paths.h"
#include <algorithm>
#include <cstdlib>
#include <pwd.h>
#include <string>
#include <unistd.h>
#include <vector>

namespace fs = std::filesystem;
namespace pc2 {
namespace {
fs::path xdg(const char* var, const char* fallback) {
    if (const char* v = std::getenv(var); v && v[0] == '/') return fs::path(v) / "pizza2-native";
    const char* home = std::getenv("HOME");
    if (!home || home[0] != '/') {
        const passwd* pw = ::getpwuid(::getuid());
        home = pw && pw->pw_dir ? pw->pw_dir : "/tmp";
    }
    return fs::path(home) / fallback / "pizza2-native";
}
// Not strcasecmp: that follows LC_CTYPE, and under tr_TR 'I' and 'i' are different letters.
bool equal_ascii_nocase(std::string_view a, std::string_view b) {
    const auto lower = [](char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; };
    return std::ranges::equal(a, b, {}, lower, lower);
}
} // namespace

Paths Paths::from_environment() {
    return {xdg("XDG_DATA_HOME", ".local/share"), xdg("XDG_CONFIG_HOME", ".config"), xdg("XDG_CACHE_HOME", ".cache"), xdg("XDG_STATE_HOME", ".local/state")};
}

std::optional<fs::path> resolve_nocase(const fs::path& root, std::string_view wp, bool allow_missing_leaf) {
    if (!wp.empty() && (wp[0] == '\\' || wp[0] == '/')) return std::nullopt;
    std::vector<std::string> parts;
    for (size_t i = 0; i < wp.size();) {
        const size_t e = std::min(wp.find_first_of("\\/", i), wp.size());
        std::string part(wp.substr(i, e - i));
        i = e + 1;
        if (part.empty() || part == ".") continue;
        if (part == ".." || part.find(':') != std::string::npos) return std::nullopt;
        parts.push_back(std::move(part));
    }
    fs::path cur = root;
    std::error_code ec;
    for (size_t i = 0; i < parts.size(); ++i) {
        if (fs::path exact = cur / parts[i]; fs::exists(exact, ec)) { cur = std::move(exact); continue; }
        bool found = false;
        for (fs::directory_iterator it(cur, ec), end; !ec && it != end; it.increment(ec))
            if (equal_ascii_nocase(it->path().filename().native(), parts[i])) { cur = it->path(); found = true; break; }
        if (found) continue;
        if (allow_missing_leaf && i + 1 == parts.size()) return cur / parts[i];
        return std::nullopt;
    }
    return cur;
}
} // namespace pc2
