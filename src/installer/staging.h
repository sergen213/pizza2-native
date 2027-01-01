#pragma once
// What imports, repairs and art packs share: they write below a locked staging directory next to the destination.
#include <chrono>
#include <fstream>
#include <memory>
#include "installer/internal.h"

namespace pc2::installer::detail {
struct Failure { Error code; std::string message; };
using MaybeFailure = std::optional<Failure>;
Failure cancelled();
Result fail(Failure);
// Keep the data, not the executable, from a verified file in staging.
MaybeFailure restore_program_content(const Paths&, const fs::path& exe);

// <state>/logs/<what>-<time>.log, mirrored into the application log.
class ImportLog {
public:
    ImportLog(const Paths&, std::string_view what);
    void line(std::string_view);
private:
    std::chrono::steady_clock::time_point start_ = std::chrono::steady_clock::now();
    fs::path file_;
    std::ofstream out_;
};

void sync_directory(const fs::path&);

// The directory is flock()ed for as long as the import runs; the kernel drops the lock with the process, which is
// how remove_stale_staging() tells an interrupted import from a running one. innoextract inherits the lock, so
// a leftover innoextract also keeps the directory alive until it has exited.
class Staging {
public:
    static std::unique_ptr<Staging> create(const fs::path& root, std::string& error);
    ~Staging();
    Staging(const Staging&) = delete;
    Staging& operator=(const Staging&) = delete;
    fs::path content() const { return dir_ / "content"; }
    int lock_fd() const { return fd_; }
    // Moves a directory of the same file system to <root>/<name>. What was there moves into the staging directory first and goes with it. When this is
    // interrupted or fails in between, the old directory comes back: here, or in remove_stale_below().
    MaybeFailure replace(std::string_view name, const fs::path& with);
private:
    explicit Staging(fs::path dir) : dir_(std::move(dir)) {}
    fs::path dir_;
    int fd_ = -1;
};
bool remove_stale_below(const fs::path& root);

MaybeFailure check_space(const fs::path& at, uint64_t need, ImportLog&);
// Runs body with a log. Exceptions become a Result.
Result guarded(const Paths&, std::string_view what, const ProgressFn&, const std::function<Result(ImportLog&)>& body);
} // namespace pc2::installer::detail
