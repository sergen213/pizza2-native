// Installations that already exist: listing, identification, validation, registration.
#include "installer/internal.h"
#include <algorithm>
#include <cstring>
#include <fcntl.h>
#include <format>
#include <fstream>
#include <unistd.h>
#include "core/log.h"

namespace pc2::installer {
namespace detail {
namespace {
// Files without which the game cannot start. Also the list to check when neither a manifest nor a known release applies.
constexpr std::string_view kRequired[] = {kExeName, "language.ldf", kMainArchive, "Resources/iso.pak", "Resources/movie.pak", "Resources/sound.pak", "Resources/update.pak"};

// "Version=1.004" as shipped in FAST FOOD TYCOON II.VER.
std::string shipped_version(const fs::path& dir) {
    const auto file = resolve_nocase(dir, "FAST FOOD TYCOON II.VER");
    std::string line;
    if (!file) return {};
    std::getline(std::ifstream(*file), line);
    const size_t eq = line.find('=');
    if (eq == line.npos) return {};
    line = line.substr(eq + 1, 12);
    return line.substr(0, line.find_first_not_of("0123456789."));
}

bool is_required(const std::string& file) {
    return std::ranges::any_of(kRequired, [name = ascii_lower(file)](std::string_view r) { return ascii_lower(r) == name; });
}

std::string source_of(const fs::path& dir) {
    if (ascii_lower(dir.string()).contains("steamapps")) return "steam";
    if (resolve_nocase(dir, "goggame-1175067557.info")) return "gog";
    return "directory";
}
} // namespace

Expected expected_files(const fs::path& game_dir) {
    using From = Expected::From;
    if (auto m = load_manifest(game_dir)) return {From::Manifest, std::move(m->files)};
    if (const auto* known = known_by_content(game_dir)) return {From::KnownRelease, files_of(*known)};
    if (const auto* known = known_by_id(game_dir.filename().string())) return {From::KnownRelease, files_of(*known)};
    Expected out;
    for (const auto f : kRequired) out.files.push_back({std::string(f), 0, {}});
    return out;
}

Validation validate(const Paths& paths, const fs::path& game_dir, bool full_hash, const ProgressFn& progress, const std::atomic<bool>* cancel) {
    using Kind = ValidationIssue::Kind;
    Validation out;
    std::error_code ec;
    if (!fs::is_directory(game_dir, ec)) {
        out.issues.push_back({game_dir.string(), Kind::Missing, "the directory does not exist"});
        return out;
    }
    out.version = identify(game_dir);
    const Expected expected = expected_files(game_dir);
    if (expected.from != Expected::From::Manifest && fs::exists(game_dir / kManifestName, ec))
        out.issues.push_back({std::string(kManifestName), Kind::Damaged, "the import record is unreadable"});

    uint64_t total = 0, done = 0;
    for (const auto& f : expected.files) total += f.size;
    for (const auto& f : expected.files) {
        if (cancel && *cancel) break;
        if (ascii_lower(f.path) == kFilmLibrary) { done += f.size; continue; }
        const auto report = [&](double fraction) { if (progress) progress({Stage::Verify, fraction, f.path}); };
        report(total ? double(done) / double(total) : 0);
        ++out.checked_files;
        const uint64_t base = done;
        done += f.size;
        const auto path = resolve_nocase(game_dir, f.path);
        if (!path && ascii_lower(f.path) == kExeName) {
            if (!cached_program_content(paths)) out.issues.push_back({f.path, Kind::Missing, "missing and program-content.bin is missing or damaged"});
            continue;
        }
        if (!path) { out.issues.push_back({f.path, Kind::Missing, "missing"}); continue; }
        const auto status = fs::status(*path, ec);
        if (!fs::is_regular_file(status)) { out.issues.push_back({f.path, Kind::Damaged, "not a file"}); continue; }
        if (!f.digest.empty()) {
            const uint64_t size = fs::file_size(*path, ec);
            if (ec || size != f.size) { out.issues.push_back({f.path, Kind::WrongSize, std::format("{} bytes instead of {}", size, f.size)}); continue; }
        }
        if (!full_hash || f.digest.empty()) {
            const int fd = ::open(path->c_str(), O_RDONLY | O_CLOEXEC);
            if (fd < 0) { out.issues.push_back({f.path, Kind::Unreadable, std::strerror(errno)}); continue; }
            ::close(fd);
            // identify() has hashed the executable anyway. Without this a changed one looks like another game version.
            if (f.digest.size() == 64 && ascii_lower(f.path) == kExeName && out.version.exe_sha256 != f.digest)
                out.issues.push_back({f.path, Kind::Damaged, "the content differs from the original"});
            continue;
        }
        uint64_t read = 0;
        const auto hash = hash_file(*path, cancel, [&](uint64_t n) { read += n; report(double(base + read) / double(total)); }, false, f.digest.size() == 32 ? Digest::Md5 : Digest::Sha256);
        if (!hash) {
            if (errno != ECANCELED) out.issues.push_back({f.path, Kind::Unreadable, std::strerror(errno)});
        } else if (hash->digest != f.digest) out.issues.push_back({f.path, Kind::Damaged, "the content differs from the original"});
    }
    for (auto& i : out.issues) i.required = i.file == game_dir.string() || is_required(i.file);
    out.ok = out.issues.empty() && !(cancel && *cancel);
    return out;
}

Installation describe(const Paths& paths, const fs::path& game_dir) {
    std::error_code ec;
    Installation out;
    out.game_dir = fs::weakly_canonical(game_dir, ec);
    if (ec || out.game_dir.empty()) out.game_dir = fs::absolute(game_dir, ec);
    if (!out.game_dir.has_filename()) out.game_dir = out.game_dir.parent_path();
    const bool in_installs = out.game_dir.parent_path() == fs::weakly_canonical(paths.installs(), ec);
    const auto manifest = load_manifest(out.game_dir);
    out.id = in_installs ? out.game_dir.filename().string() : "ext-" + sha256_text(out.game_dir.native()).substr(0, 12);
    out.managed = manifest.has_value() || in_installs;
    out.version = identify(out.game_dir);
    if (manifest) {
        out.imported_at = manifest->imported_at;
        if (const bool known = out.version.supported; out.version.exe_sha256.empty()) { out.version = manifest->version; out.version.supported = known; }
    }
    if (out.managed) out.version.source = "gog";
    return out;
}
} // namespace detail

using namespace detail;

GameVersion identify(const fs::path& game_dir) {
    try {
        GameVersion v{"unknown", "No " + std::string(kExeName) + " found", source_of(game_dir), {}, false};
        const auto exe = resolve_nocase(game_dir, kExeName);
        if (!exe) {
            if (const auto* known = known_by_content(game_dir)) { v.id = known->id; v.label = known->label; v.supported = true; }
            return v;
        }
        const auto hash = hash_file(*exe);
        if (!hash) return v;
        v.exe_sha256 = hash->digest;
        if (hash->digest == kSupportedExe) {
            const auto* known = known_by_content(game_dir);
            v.id = known ? known->id : "gog-1.004";
            v.label = known ? known->label : "Pizza Connection 2 1.004, unknown language or modified text";
            v.supported = true;
        } else {
            const std::string shipped = shipped_version(game_dir);
            v.label = std::format("Pizza Connection 2{}{} (unrecognised executable {})", shipped.empty() ? "" : " ", shipped, hash->digest.substr(0, 12));
        }
        return v;
    } catch (const std::exception& e) {
        log::error(log::Cat::Installer, "identify {}: {}", game_dir.string(), e.what());
        return {"unknown", "Unreadable", "directory", {}, false};
    }
}

Validation validate(const Paths& paths, const fs::path& game_dir, bool full_hash) {
    try {
        return detail::validate(paths, game_dir, full_hash, {}, nullptr);
    } catch (const std::exception& e) {
        Validation out;
        out.issues.push_back({game_dir.string(), ValidationIssue::Kind::Unreadable, e.what()});
        return out;
    }
}

std::vector<Installation> list_installations(const Paths& paths) {
    std::vector<Installation> out;
    try {
        const auto add = [&](const fs::path& dir) {
            auto i = describe(paths, dir);
            if (!std::ranges::contains(out, i.game_dir, &Installation::game_dir)) out.push_back(std::move(i));
        };
        const Registry registry = load_registry(paths);
        std::vector<fs::path> roots{paths.installs()};
        roots.insert(roots.end(), registry.import_roots.begin(), registry.import_roots.end());
        for (const auto& root : roots) {
            std::error_code ec;
            std::vector<fs::path> dirs;
            for (fs::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
                std::error_code ignored;
                const fs::path& dir = it->path();
                if (!it->is_directory(ignored) || dir.filename().native().contains(kStagingInfix)) continue;
                // Below our own directory a game without a manifest is still ours (and repairable).
                if (load_manifest(dir) || (root == roots.front() && (fs::exists(dir / kManifestName, ignored) || resolve_nocase(dir, kMainArchive)))) dirs.push_back(dir);
            }
            std::ranges::sort(dirs);
            for (const auto& d : dirs) add(d);
        }
        for (const auto& d : registry.directories)
            if (resolve_nocase(d, kMainArchive) || load_manifest(d)) add(d);
    } catch (const std::exception& e) {
        log::error(log::Cat::Installer, "listing installations: {}", e.what());
    }
    return out;
}

Result register_directory(const Paths& paths, const fs::path& game_dir) {
    try {
        std::error_code ec;
        const fs::path dir = fs::canonical(game_dir, ec);
        if (ec || !fs::is_directory(dir, ec)) return {Error::NotFound, std::format("\"{}\" is not a directory.", game_dir.string()), {}};
        if (!resolve_nocase(dir, kExeName) || !resolve_nocase(dir, kMainArchive))
            return {Error::NotPizza2, std::format("\"{}\" does not contain Pizza Connection 2: {} and {} are expected there.", dir.string(), kExeName, kMainArchive), {}};
        if (!valid_utf8(dir.native())) return {Error::Io, "The directory name is not valid UTF-8.", {}};
        const auto known = list_installations(paths);
        if (const auto it = std::ranges::find(known, dir, &Installation::game_dir); it != known.end()) return {Error::None, {}, *it};
        Registry registry = load_registry(paths);
        registry.directories.push_back(dir.string());
        if (!save_registry(paths, registry)) return {Error::Io, std::format("The list of installations in \"{}\" cannot be written.", paths.data.string()), {}};
        log::info(log::Cat::Installer, "registered {}", dir.string());
        Installation registered = describe(paths, dir);
        if (registered.version.supported) program_content(paths, dir);
        return {Error::None, {}, std::move(registered)};
    } catch (const std::exception& e) {
        return {Error::Io, e.what(), {}};
    }
}
} // namespace pc2::installer
