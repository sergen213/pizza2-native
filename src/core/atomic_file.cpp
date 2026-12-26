#include "core/atomic_file.h"
#include <cerrno>
#include <fcntl.h>
#include <format>
#include <unistd.h>

namespace fs = std::filesystem;
namespace pc2 {
namespace {
bool write_all(int fd, std::string_view data) {
    while (!data.empty()) {
        const ssize_t n = ::write(fd, data.data(), data.size());
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) return false;
        data.remove_prefix(size_t(n));
    }
    return true;
}
} // namespace

bool write_file_atomic(const fs::path& path, std::string_view data, unsigned mode) {
    std::error_code ec;
    fs::path target = path;
    if (fs::is_symlink(path, ec)) target = fs::weakly_canonical(path, ec);
    if (ec && target.empty()) target = path;
    const fs::path dir = target.has_parent_path() ? target.parent_path() : fs::path(".");
    fs::create_directories(dir, ec);
    const fs::path tmp = target.string() + std::format(".{}.tmp", ::getpid());
    ::unlink(tmp.c_str());                      // a left one may have other permissions
    const int fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, mode);
    if (fd < 0) return false;
    bool ok = write_all(fd, data) && ::fsync(fd) == 0;
    ok = ::close(fd) == 0 && ok;
    ok = ok && ::rename(tmp.c_str(), target.c_str()) == 0;
    if (!ok) { ::unlink(tmp.c_str()); return false; }
    if (const int d = ::open(dir.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC); d >= 0) { ::fsync(d); ::close(d); }
    return true;
}
} // namespace pc2
