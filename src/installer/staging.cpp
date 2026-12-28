#include "installer/staging.h"
#include <cstring>
#include <fcntl.h>
#include <format>
#include <random>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#include "core/log.h"
#include "version.h"

namespace pc2::installer::detail {
namespace {
constexpr std::string_view kMarker = ".pizza2-native-staging";
constexpr std::string_view kStagingPrefix = "pizza2.staging-";
constexpr std::string_view kPrevious = "previous";      // what Staging::replace() took away

// Moves back what replace() took away and did not replace. False when that failed: then the staging directory has the only copy.
bool put_back(const fs::path& dir) {
    std::error_code ec, end_of_list;
    for (fs::directory_iterator it(dir / kPrevious, end_of_list), end; !end_of_list && it != end; it.increment(end_of_list)) {
        const fs::path target = dir.parent_path() / it->path().filename();
        if (fs::exists(fs::symlink_status(target, ec))) continue;
        fs::rename(it->path(), target, ec);
        if (ec) { log::error(log::Cat::Installer, "cannot move {} back to {}: {}", it->path().string(), target.string(), ec.message()); return false; }
        log::info(log::Cat::Installer, "restored {}", target.string());
    }
    return true;
}

void discard(const fs::path& dir) {
    if (!put_back(dir)) return;
    std::error_code ec;
    // The marker goes last, so that an interrupted cleanup is still recognised as ours.
    fs::remove_all(dir / "content", ec);
    fs::remove_all(dir / kPrevious, ec);
    fs::remove_all(dir, ec);
    if (ec) log::warn(log::Cat::Installer, "cannot remove {}: {}", dir.string(), ec.message());
}
} // namespace

Failure cancelled() { return {Error::Cancelled, "Cancelled."}; }
Result fail(Failure f) { return {f.code, std::move(f.message), {}}; }

ImportLog::ImportLog(const Paths& paths, std::string_view what) {
    const fs::path dir = paths.log_file().parent_path();
    std::error_code ec;
    fs::create_directories(dir, ec);
    file_ = dir / std::format("{}-{:%Y%m%d-%H%M%S}.log", what, std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()));
    out_.open(file_, std::ios::app);
    line(std::format("pizza2-native {} {} {}", PC2_VERSION, what, iso_time()));
}

void ImportLog::line(std::string_view s) {
    const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - start_).count();
    out_ << std::format("[{:8.3f}] {}", t, s) << std::endl;
    log::debug(log::Cat::Installer, "{}", s);
}

void sync_directory(const fs::path& p) {
    if (const int fd = ::open(p.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC); fd >= 0) { ::fsync(fd); ::close(fd); }
}

std::unique_ptr<Staging> Staging::create(const fs::path& root, std::string& error) {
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

Staging::~Staging() {
    discard(dir_);
    if (fd_ >= 0) ::close(fd_);
}

MaybeFailure Staging::replace(std::string_view name, const fs::path& with) {
    const fs::path root = dir_.parent_path(), target = root / name, previous = dir_ / kPrevious;
    std::error_code ec;
    if (fs::exists(fs::symlink_status(target, ec))) {
        fs::create_directory(previous, ec);
        if (!ec) fs::rename(target, previous / name, ec);
        if (ec) return Failure{Error::Io, std::format("\"{}\" could not be replaced: {}.", target.string(), ec.message())};
    }
    fs::rename(with, target, ec);
    if (ec) return Failure{Error::Io, std::format("\"{}\" could not be created: {}.", target.string(), ec.message())};
    sync_directory(root);
    return std::nullopt;
}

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
            discard(dir);
            log::info(log::Cat::Installer, "removed interrupted import {}", dir.string());
            any = true;
        }
        ::close(fd);
    }
    return any;
}

MaybeFailure check_space(const fs::path& at, uint64_t need, ImportLog& log) {
    const uint64_t have = free_bytes(at);
    log.line(std::format("space: need {} bytes, have {} at {}", need, have, at.string()));
    if (have >= need) return std::nullopt;
    return Failure{Error::NoSpace, std::format("Not enough free space at \"{}\": {} MB needed, {} MB available.", at.string(), (need + 999'999) / 1'000'000, have / 1'000'000)};
}

Result guarded(const Paths& paths, std::string_view what, const ProgressFn& progress, const std::function<Result(ImportLog&)>& body) {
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
} // namespace pc2::installer::detail
