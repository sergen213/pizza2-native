// Import and repair. Everything is written below a locked staging directory next to the destination and becomes
// visible through one rename (import) or one rename per file (repair).
#include "installer/internal.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <format>
#include <fstream>
#include <memory>
#include <random>
#include <set>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#include "core/atomic_file.h"
#include "core/log.h"
#include "version.h"

namespace pc2::installer {
namespace detail {
namespace {
constexpr std::string_view kMarker = ".pizza2-native-staging";
constexpr std::string_view kStagingPrefix = "pizza2.staging-";

struct Failure { Error code; std::string message; };
using MaybeFailure = std::optional<Failure>;
Failure cancelled() { return {Error::Cancelled, "Cancelled."}; }

// <state>/logs/import-<time>.log, mirrored into the application log.
class ImportLog {
public:
    ImportLog(const Paths& paths, std::string_view what) {
        const fs::path dir = paths.log_file().parent_path();
        std::error_code ec;
        fs::create_directories(dir, ec);
        file_ = dir / std::format("{}-{:%Y%m%d-%H%M%S}.log", what, std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()));
        out_.open(file_, std::ios::app);
        line(std::format("pizza2-native {} {} {}", PC2_VERSION, what, iso_time()));
    }
    void line(std::string_view s) {
        const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - start_).count();
        out_ << std::format("[{:8.3f}] {}", t, s) << std::endl;
        log::debug(log::Cat::Installer, "{}", s);
    }
private:
    std::chrono::steady_clock::time_point start_ = std::chrono::steady_clock::now();
    fs::path file_;
    std::ofstream out_;
};

void sync_directory(const fs::path& p) {
    if (const int fd = ::open(p.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC); fd >= 0) { ::fsync(fd); ::close(fd); }
}

// The directory is flock()ed for as long as the import runs; the kernel drops the lock with the process, which is
// how remove_stale_staging() tells an interrupted import from a running one. innoextract inherits the lock, so
// a leftover innoextract also keeps the directory alive until it has exited.
class Staging {
public:
    static std::unique_ptr<Staging> create(const fs::path& root, std::string& error) {
        for (int attempt = 0; attempt < 5; ++attempt) {
            std::random_device random;
            const fs::path dir = root / std::format("{}{:08x}{:08x}", kStagingPrefix, random(), random());
            if (::mkdir(dir.c_str(), 0700) != 0) {
                if (errno == EEXIST) continue;
                error = std::format("\"{}\" is not writable: {}.", root.string(), std::strerror(errno));
                return nullptr;
            }
            std::unique_ptr<Staging> s(new Staging(dir));
            s->fd_ = ::open(dir.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
            // Some network and FUSE filesystems have no locks; the import itself does not depend on it.
            // A concurrent cleanup may take the still empty directory for a stale one: it then holds the lock or
            // has already deleted the directory, and we try again under another name.
            if (s->fd_ >= 0 && ::flock(s->fd_, LOCK_EX | LOCK_NB) != 0 && errno == EWOULDBLOCK) continue;
            std::error_code ec;
            if (!std::ofstream(dir / kMarker) || !fs::create_directory(s->content(), ec)) continue;
            return s;
        }
        error = std::format("No temporary directory can be created in \"{}\".", root.string());
        return nullptr;
    }
    ~Staging() {
        std::error_code ec;
        fs::remove_all(dir_, ec);
        if (ec) log::warn(log::Cat::Installer, "cannot remove {}: {}", dir_.string(), ec.message());
        if (fd_ >= 0) ::close(fd_);
    }
    Staging(const Staging&) = delete;
    Staging& operator=(const Staging&) = delete;
    fs::path content() const { return dir_ / "content"; }
    int lock_fd() const { return fd_; }
private:
    explicit Staging(fs::path dir) : dir_(std::move(dir)) {}
    fs::path dir_;
    int fd_ = -1;
};

bool remove_stale_below(const fs::path& root) {
    bool any = false;
    std::error_code ec;
    std::vector<fs::path> dirs;
    for (fs::directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec))
        if (it->path().filename().native().starts_with(kStagingPrefix)) dirs.push_back(it->path());
    for (const auto& dir : dirs) {
        std::error_code ignored;
        const int fd = ::open(dir.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
        if (fd < 0) continue;
        // Only what we marked, or an empty directory from a crash before the marker was written.
        const bool ours = fs::exists(dir / kMarker, ignored) || fs::is_empty(dir, ignored);
        if (ours && (::flock(fd, LOCK_EX | LOCK_NB) == 0 || errno != EWOULDBLOCK)) {
            // The marker goes last, so that an interrupted cleanup is still recognised as ours.
            fs::remove_all(dir / "content", ignored);
            fs::remove_all(dir, ignored);
            log::info(log::Cat::Installer, "removed interrupted import {}", dir.string());
            any = true;
        }
        ::close(fd);
    }
    return any;
}

struct Tree { std::vector<FileEntry> files; std::string error; };
// Regular files below root. innoextract never creates links or devices, so any means tampering.
Tree walk(const fs::path& root) {
    Tree out;
    for (const auto& e : fs::recursive_directory_iterator(root)) {
        const auto type = e.symlink_status().type();
        const std::string rel = e.path().lexically_relative(root).string();
        if (type == fs::file_type::directory) continue;
        if (type != fs::file_type::regular) { out.error = std::format("\"{}\" is not a regular file", rel); return out; }
        out.files.push_back({rel, e.file_size(), {}});
    }
    return out;
}

// Removes everything that is not in keep, then directories left empty.
void prune(const fs::path& root, const std::vector<FileEntry>& keep) {
    std::set<std::string_view> wanted;
    for (const auto& f : keep) wanted.insert(f.path);
    std::vector<fs::path> dirs, files;
    for (const auto& e : fs::recursive_directory_iterator(root)) {
        if (e.is_directory()) dirs.push_back(e.path());
        else if (!wanted.contains(e.path().lexically_relative(root).native())) files.push_back(e.path());
    }
    std::error_code ec;
    for (const auto& f : files) fs::remove(f, ec);
    std::ranges::sort(dirs, std::greater{}); // children before parents
    for (const auto& d : dirs) ::rmdir(d.c_str());
}

// Extracts the given paths of the installer (all when empty) into content.
MaybeFailure extract(const Listing& setup, const Staging& staging, const std::vector<std::string>& include, ImportLog& log, const ProgressFn& progress, const std::atomic<bool>& cancel) {
    const auto tool = find_innoextract();
    if (!tool) return Failure{Error::Io, "innoextract was not found."};
    // --extract with --test stops at the first checksum error instead of only warning about it.
    std::vector<std::string> args{"--extract", "--test", "--color=0", "--progress=1", "--output-dir", staging.content().string()};
    if (!setup.info.bin_files.empty()) args.push_back("--gog");
    for (const auto& i : include) { args.push_back("--include"); args.push_back("/" + i); }
    args.push_back(setup.info.path.string());
    log.line(std::format("running {} ({} filters)", tool->string(), include.size()));

    Progress state{Stage::Extract, 0, {}};
    std::string reason, first_error;
    const auto child = run_child(*tool, args, [&](std::string_view text, bool is_stderr) {
        const auto parsed = parse_extract_line(text);
        if (parsed.fraction || !parsed.file.empty()) {
            if (parsed.fraction) state.fraction = std::max(state.fraction, *parsed.fraction);
            if (!parsed.file.empty()) state.current_file = parsed.file;
            if (progress) progress(state);
            return;
        }
        if (text.starts_with("\x1b[K")) text.remove_prefix(3);
        if (text.empty()) return;
        log.line(std::format("innoextract: {}", text));
        constexpr std::string_view kReason = "error reason: ";
        if (const size_t at = text.find(kReason); at != text.npos && reason.empty()) reason = text.substr(at + kReason.size());
        if (is_stderr && first_error.empty()) first_error = text;
    }, &cancel, staging.lock_fd());

    if (child.cancelled || cancel) return cancelled();
    if (!child.started) return Failure{Error::ExtractFailed, std::format("innoextract could not be started: {}", child.error)};
    if (child.exit_code == 0) return std::nullopt;
    log.line(std::format("innoextract failed with exit code {} {}", child.exit_code, child.error));
    if (reason.contains("could not open slice")) {
        const size_t a = reason.find('"'), b = reason.rfind('"');
        return Failure{Error::MissingBin, std::format("The installer has more parts. Put \"{}\" next to it and try again.", a < b ? reason.substr(a + 1, b - a - 1) : "the .bin files")};
    }
    if (free_bytes(staging.content()) < (1u << 20)) return Failure{Error::NoSpace, "The disk is full."};
    if (reason.empty()) reason = !first_error.empty() ? first_error : !child.error.empty() ? child.error : std::format("exit code {}", child.exit_code);
    return Failure{Error::ExtractFailed, std::format("The installer could not be unpacked; it is probably damaged. ({})", reason)};
}

MaybeFailure check_space(const fs::path& at, uint64_t need, ImportLog& log) {
    const uint64_t have = free_bytes(at);
    log.line(std::format("space: need {} bytes, have {} at {}", need, have, at.string()));
    if (have >= need) return std::nullopt;
    return Failure{Error::NoSpace, std::format("Not enough free space at \"{}\": {} MB needed, {} MB available.", at.string(), (need + 999'999) / 1'000'000, have / 1'000'000)};
}

std::optional<Failure> hash_installer(InstallerInfo& info, ImportLog& log, const ProgressFn& progress, const std::atomic<bool>& cancel) {
    uint64_t done = 0;
    const auto hash = hash_file(info.path, &cancel, [&](uint64_t n) {
        done += n;
        if (progress) progress({Stage::Inspect, info.file_size ? std::min(1.0, double(done) / double(info.file_size)) : 1.0, info.path.filename().string()});
    });
    if (!hash) return errno == ECANCELED ? cancelled() : Failure{Error::Io, std::format("The installer cannot be read: {}.", std::strerror(errno))};
    info.sha256 = hash->digest;
    log.line(std::format("installer {} ({} bytes, sha256 {}), \"{}\" {} build {}, Inno Setup {}, {} part(s)", info.path.string(), info.file_size, info.sha256, info.title, info.setup_version, info.build_id, info.inno_version, info.bin_files.size() + 1));
    return std::nullopt;
}

// Fills in the SHA-256 and flushes each file. Paths are relative to dir.
MaybeFailure hash_files(const fs::path& dir, std::vector<FileEntry>& files, const ProgressFn& progress, const std::atomic<bool>& cancel) {
    uint64_t total = 0, done = 0;
    for (const auto& f : files) total += f.size;
    for (auto& f : files) {
        const auto hash = hash_file(dir / f.path, &cancel, [&](uint64_t n) {
            done += n;
            if (progress) progress({Stage::Verify, total ? std::min(1.0, double(done) / double(total)) : 1.0, f.path});
        }, true);
        if (!hash) return errno == ECANCELED ? cancelled() : Failure{errno == ENOSPC ? Error::NoSpace : Error::Io, std::format("\"{}\" could not be written: {}.", f.path, std::strerror(errno))};
        f.digest = hash->digest;
        f.size = hash->size;
    }
    return std::nullopt;
}

Manifest make_manifest(const InstallerInfo& info, std::string id, const GameVersion& version, std::vector<FileEntry> files) {
    return {std::move(id), iso_time(), PC2_VERSION, version, info.path.filename().string(), info.path.string(), info.sha256, info.setup_version, info.build_id, info.inno_version, info.file_size, info.languages, std::move(files)};
}

bool same_files(const std::vector<FileEntry>& a, const std::vector<FileEntry>& b) {
    return std::ranges::equal(a, b, [](const FileEntry& x, const FileEntry& y) { return x.digest == y.digest && ascii_lower(x.path) == ascii_lower(y.path); });
}

Result already_imported(const Paths& paths, const fs::path& dir) {
    auto existing = describe(paths, dir);
    const bool intact = detail::validate(dir, false, {}, nullptr).ok;
    std::string text = std::format("This game is already imported in \"{}\"{}", dir.string(), intact ? "." : ", but files are missing or damaged. Repair it instead.");
    return {Error::AlreadyImported, std::move(text), std::move(existing)};
}

Result fail(Failure f) { return {f.code, std::move(f.message), {}}; }

Result import_into(const Paths& paths, Listing& setup, const fs::path& root, ImportLog& log, const ProgressFn& progress, const std::atomic<bool>& cancel) {
    const InstallerInfo& info = setup.info;
    std::string error;
    const auto staging = Staging::create(root, error);
    if (!staging) return {Error::Io, error, {}};
    std::set<std::string> include;
    for (const auto& f : setup.layout.kept) include.insert(setup.layout.root + f.path.substr(0, f.path.find('/')));
    if (auto f = extract(setup, *staging, {include.begin(), include.end()}, log, progress, cancel)) return fail(std::move(*f));

    Tree tree = walk(staging->content());
    if (!tree.error.empty()) return {Error::InvalidData, std::format("Refusing this installer: {}.", tree.error), {}};
    Layout layout = plan_layout(tree.files);
    if (!layout.error.empty()) return {Error::InvalidData, std::format("Refusing this installer: {}.", layout.error), {}};
    if (!layout.found) return {Error::NotPizza2, "The installer does not contain Pizza Connection 2.", {}};
    if (setup.layout.found) {
        // Both lists are ordered by the installer's own spelling, so compare them position-independently.
        std::set<std::string> got;
        for (const auto& f : layout.kept) got.insert(std::format("{} {}", ascii_lower(f.path), f.size));
        for (const auto& f : setup.layout.kept)
            if (!got.contains(std::format("{} {}", ascii_lower(f.path), f.size))) return {Error::InvalidData, std::format("\"{}\" was not unpacked completely.", f.path), {}};
    }
    const fs::path game = staging->content() / layout.root;
    prune(game, layout.kept);
    if (auto f = hash_files(game, layout.kept, progress, cancel)) return fail(std::move(*f));
    log.line(std::format("extracted and hashed {} files, game root \"{}\"", layout.kept.size(), layout.root));

    if (progress) progress({Stage::Commit, 0, {}});
    GameVersion version = identify(game);
    version.source = "gog";
    std::string id = version.supported ? version.id : "gog-" + version.exe_sha256.substr(0, 12);
    std::error_code ec;
    for (int n = 1; fs::exists(fs::symlink_status(root / id, ec)); ++n) {
        if (const auto existing = load_manifest(root / id); existing && same_files(existing->files, layout.kept)) return already_imported(paths, root / id);
        // Same executable but other data, or a directory that is not ours: leave it alone and pick another name.
        id = std::format("{}-{}{}", id.substr(0, id.find("-build-")), "build-" + info.sha256.substr(0, 8), n > 1 ? std::format("-{}", n) : "");
    }
    if (!write_file_atomic(game / kManifestName, to_json(make_manifest(info, id, version, layout.kept)))) return {Error::Io, "The import record could not be written.", {}};
    for (const auto& e : fs::recursive_directory_iterator(game))
        if (e.is_directory()) sync_directory(e.path());
    sync_directory(game);
    if (cancel) return fail(cancelled());

    const fs::path target = root / id;
    if (::renameat2(AT_FDCWD, game.c_str(), AT_FDCWD, target.c_str(), RENAME_NOREPLACE) != 0
        && !((errno == EINVAL || errno == ENOSYS) && !fs::exists(target, ec) && ::rename(game.c_str(), target.c_str()) == 0))
        return {Error::Io, std::format("\"{}\" could not be created: {}.", target.string(), std::strerror(errno)), {}};
    sync_directory(root);
    log.line(std::format("imported {} into {}", version.label, target.string()));
    if (version.supported) program_content(paths, target);
    return {Error::None, version.supported ? "" : "The import is complete, but this version of the game is not one this program has been verified with.", describe(paths, target)};
}

Result import_impl(const Paths& paths, const fs::path& setup_exe, const fs::path& destination, const ProgressFn& progress, const std::atomic<bool>& cancel, ImportLog& log) {
    if (progress) progress({Stage::Inspect, 0, {}});
    Listing setup = read_installer(setup_exe);
    if (setup.info.code != Error::None) return {setup.info.code, setup.info.error, {}};
    if (auto f = hash_installer(setup.info, log, progress, cancel)) return fail(std::move(*f));

    std::error_code ec;
    const bool custom = !destination.empty();
    fs::path root = custom ? destination : paths.installs();
    if (progress) progress({Stage::CheckSpace, 0, {}});
    if (auto f = check_space(root, setup.info.required_bytes, log)) return fail(std::move(*f));
    fs::path existing = fs::absolute(root, ec);
    while (!fs::exists(existing, ec) && existing.has_relative_path()) existing = existing.parent_path();
    existing = fs::weakly_canonical(existing, ec);
    fs::create_directories(root, ec);
    if (ec || !fs::is_directory(root, ec)) return {Error::Io, std::format("\"{}\" cannot be created: {}.", root.string(), ec ? ec.message() : "it is not a directory"), {}};
    root = fs::canonical(root);
    remove_stale_staging(paths);

    for (const auto& i : list_installations(paths)) {
        if (i.game_dir.parent_path() != root) continue;
        if (const auto m = load_manifest(i.game_dir); m && m->installer_sha256 == setup.info.sha256) return already_imported(paths, i.game_dir);
    }
    if (custom && root != fs::weakly_canonical(paths.installs(), ec)) {
        // Before staging starts, so that an interrupted import there is found again.
        if (!valid_utf8(root.native())) return {Error::Io, "The destination name is not valid UTF-8.", {}};
        Registry registry = load_registry(paths);
        if (!std::ranges::contains(registry.import_roots, root.string())) {
            registry.import_roots.push_back(root.string());
            if (!save_registry(paths, registry)) return {Error::Io, std::format("\"{}\" is not writable.", paths.data.string()), {}};
        }
    }
    Result result = import_into(paths, setup, root, log, progress, cancel);
    if (!result) // directories we created ourselves; rmdir() refuses those that are in use
        for (fs::path p = root; p != existing && ::rmdir(p.c_str()) == 0;) p = p.parent_path();
    return result;
}

MaybeFailure replace_file(const fs::path& game_dir, const fs::path& staged, const std::string& rel) {
    std::error_code ec;
    fs::path target = game_dir / rel;
    if (const auto found = resolve_nocase(game_dir, rel, true)) target = *found; // keep the spelling on disk
    fs::create_directories(target.parent_path(), ec);
    const fs::path parent = fs::canonical(target.parent_path(), ec);
    const auto inside = ec ? fs::path("..") : parent.lexically_relative(fs::canonical(game_dir, ec));
    if (inside.empty() || *inside.begin() == "..") return Failure{Error::Io, std::format("\"{}\" leads outside the installation.", rel)};
    if (::rename(staged.c_str(), target.c_str()) != 0) return Failure{Error::Io, std::format("\"{}\" could not be replaced: {}.", rel, std::strerror(errno))};
    sync_directory(parent);
    return std::nullopt;
}

Result repair_impl(const Paths& paths, const Installation& installation, const fs::path& setup_exe, const ProgressFn& progress, const std::atomic<bool>& cancel, ImportLog& log) {
    const Installation current = describe(paths, installation.game_dir);
    const fs::path& dir = current.game_dir;
    if (!current.managed) return {Error::InvalidData, "This installation was not imported by this program and is never changed. Import your GOG installer to get a copy that can be repaired.", current};
    remove_stale_staging(paths);

    const auto manifest = load_manifest(dir);
    std::vector<FileEntry> bad;
    if (manifest) {
        const Validation found = detail::validate(dir, true, progress, &cancel);
        if (cancel) return fail(cancelled());
        for (const auto& i : found.issues) {
            log.line(std::format("bad: {} ({})", i.file, i.detail));
            bad.push_back(*std::ranges::find(manifest->files, i.file, &FileEntry::path));
        }
        if (bad.empty()) return {Error::None, "All files are intact.", current};
    } else log.line("no usable import record: comparing every file with the installer");

    Listing setup = read_installer(setup_exe);
    if (setup.info.code != Error::None) return {setup.info.code, setup.info.error, current};
    if (!manifest) bad = setup.layout.kept;
    // Without a file list from the installer (RAR parts) everything has to be extracted.
    std::vector<std::string> include;
    if (setup.layout.found)
        for (const auto& b : bad) {
            const auto it = std::ranges::find(setup.layout.kept, ascii_lower(b.path), [](const FileEntry& f) { return ascii_lower(f.path); });
            if (it == setup.layout.kept.end()) return {Error::InvalidData, std::format("This installer does not contain \"{}\". Use the installer the game was imported from.", b.path), current};
            include.push_back(setup.layout.root + it->path);
        }
    if (auto f = hash_installer(setup.info, log, progress, cancel)) return fail(std::move(*f));

    uint64_t need = kHeadroom;
    for (const auto& b : bad) need += b.size;
    if (!setup.layout.found) need = setup.info.required_bytes;
    if (progress) progress({Stage::CheckSpace, 0, {}});
    if (auto f = check_space(dir.parent_path(), need, log)) return fail(std::move(*f));

    std::string error;
    const auto staging = Staging::create(dir.parent_path(), error);
    if (!staging) return {Error::Io, error, current};
    if (auto f = extract(setup, *staging, include, log, progress, cancel)) return fail(std::move(*f));
    const Tree tree = walk(staging->content());
    if (!tree.error.empty()) return {Error::InvalidData, std::format("Refusing this installer: {}.", tree.error), current};
    const Layout layout = setup.layout.found ? setup.layout : plan_layout(tree.files);
    if (!layout.found) return {Error::NotPizza2, "The installer does not contain Pizza Connection 2.", current};
    if (!setup.layout.found && !manifest) bad = layout.kept;
    const fs::path source = staging->content() / layout.root;

    std::vector<FileEntry> fresh;
    for (const auto& b : bad) {
        const auto path = resolve_nocase(source, b.path);
        if (!path) return {Error::InvalidData, std::format("This installer did not deliver \"{}\".", b.path), current};
        fresh.push_back({path->lexically_relative(source).string(), b.size, {}});
    }
    if (auto f = hash_files(source, fresh, progress, cancel)) return fail(std::move(*f));
    // Everything is checked before the first file is replaced.
    for (size_t i = 0; manifest && i < bad.size(); ++i)
        if (fresh[i].digest != bad[i].digest) return {Error::InvalidData, std::format("This installer has a different version of \"{}\". Use the installer the game was imported from.", bad[i].path), current};

    if (progress) progress({Stage::Commit, 0, {}});
    size_t replaced = 0;
    for (size_t i = 0; i < bad.size(); ++i) {
        if (cancel) return fail(cancelled()); // each file is replaced atomically, so stopping here is safe
        if (!manifest) {
            const auto existing = resolve_nocase(dir, bad[i].path);
            const auto hash = existing ? hash_file(*existing, &cancel) : std::nullopt;
            if (hash && hash->digest == fresh[i].digest) continue;
        }
        if (auto f = replace_file(dir, source / fresh[i].path, bad[i].path)) return fail(std::move(*f));
        log.line(std::format("restored {}", bad[i].path));
        ++replaced;
    }
    if (!manifest) {
        GameVersion version = identify(dir);
        version.source = "gog";
        if (!write_file_atomic(dir / kManifestName, to_json(make_manifest(setup.info, dir.filename().string(), version, fresh)))) return {Error::Io, "The import record could not be written.", current};
    }
    log.line(std::format("repair finished, {} file(s) restored", replaced));
    return {Error::None, std::format("{} file(s) restored.", replaced), describe(paths, dir)};
}

template <class F> Result guarded(const Paths& paths, std::string_view what, const ProgressFn& progress, F&& body) {
    Result r;
    try {
        ImportLog log(paths, what);
        try {
            r = body(log);
        } catch (const std::exception& e) {
            r = {Error::Io, e.what(), {}};
        }
        if (!r) log.line(std::format("{} failed: {}", what, r.message));
    } catch (const std::exception& e) {
        r = {Error::Io, e.what(), {}};
    }
    if (r && progress) progress({Stage::Done, 1, {}});
    return r;
}
} // namespace
} // namespace detail

Result import_gog(const Paths& paths, const std::filesystem::path& setup_exe, const std::filesystem::path& destination_root, const ProgressFn& progress, const std::atomic<bool>& cancel) {
    return detail::guarded(paths, "import", progress, [&](auto& log) { return detail::import_impl(paths, setup_exe, destination_root, progress, cancel, log); });
}

Result repair(const Paths& paths, const Installation& installation, const std::filesystem::path& setup_exe, const ProgressFn& progress, const std::atomic<bool>& cancel) {
    return detail::guarded(paths, "repair", progress, [&](auto& log) { return detail::repair_impl(paths, installation, setup_exe, progress, cancel, log); });
}

bool remove_stale_staging(const Paths& paths) {
    try {
        bool any = detail::remove_stale_below(paths.installs());
        const auto registry = detail::load_registry(paths);
        for (const auto& root : registry.import_roots) any = detail::remove_stale_below(root) || any;
        // Repairing an import that was moved and registered again stages next to it.
        for (const std::filesystem::path dir : registry.directories)
            if (detail::load_manifest(dir)) any = detail::remove_stale_below(dir.parent_path()) || any;
        return any;
    } catch (const std::exception& e) {
        log::error(log::Cat::Installer, "cleaning up interrupted imports: {}", e.what());
        return false;
    }
}
} // namespace pc2::installer
