#include "installer/internal.h"
#include <algorithm>
#include <cerrno>
#include <charconv>
#include <chrono>
#include <csignal>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

extern char** environ;

namespace pc2::installer::detail {
namespace {
struct Fd {
    int fd = -1;
    Fd() = default;
    explicit Fd(int f) : fd(f) {}
    Fd(const Fd&) = delete;
    Fd& operator=(const Fd&) = delete;
    ~Fd() { reset(); }
    void reset(int f = -1) { if (fd >= 0) ::close(fd); fd = f; }
};

// Descriptors at 10 and up, so that the child's dup2() onto 1, 2 and 3 cannot clobber one still needed.
bool high_pipe(Fd& r, Fd& w) {
    int p[2];
    if (::pipe2(p, O_CLOEXEC) != 0) return false;
    const Fd a(p[0]), b(p[1]);
    r.reset(::fcntl(a.fd, F_DUPFD_CLOEXEC, 10));
    w.reset(::fcntl(b.fd, F_DUPFD_CLOEXEC, 10));
    return r.fd >= 0 && w.fd >= 0;
}

struct LineBuffer {
    std::string pending;
    void feed(std::string_view data, const LineFn& fn, bool is_stderr) {
        while (!data.empty()) {
            const size_t e = data.find_first_of("\r\n");
            pending += data.substr(0, e);
            if (e == data.npos) return;
            flush(fn, is_stderr);
            data.remove_prefix(e + 1);
        }
    }
    void flush(const LineFn& fn, bool is_stderr) {
        if (!pending.empty()) fn(pending, is_stderr);
        pending.clear();
    }
};
} // namespace

ChildResult run_child(const fs::path& program, const std::vector<std::string>& args, const LineFn& on_line, const std::atomic<bool>* cancel, int inherit_fd) {
    ChildResult result;
    Fd out_r, out_w, err_r, err_w, keep;
    if (!high_pipe(out_r, out_w) || !high_pipe(err_r, err_w)) { result.error = std::strerror(errno); return result; }
    if (inherit_fd >= 0) keep.reset(::fcntl(inherit_fd, F_DUPFD_CLOEXEC, 10));

    posix_spawn_file_actions_t files;
    posix_spawnattr_t attr;
    ::posix_spawn_file_actions_init(&files);
    ::posix_spawnattr_init(&attr);
    ::posix_spawn_file_actions_addopen(&files, 0, "/dev/null", O_RDONLY, 0);
    ::posix_spawn_file_actions_adddup2(&files, out_w.fd, 1);
    ::posix_spawn_file_actions_adddup2(&files, err_w.fd, 2);
    if (keep.fd >= 0) ::posix_spawn_file_actions_adddup2(&files, keep.fd, 3);
    ::posix_spawn_file_actions_addclosefrom_np(&files, keep.fd >= 0 ? 4 : 3);
    // Default SIGPIPE makes the child die on its next progress line if we are killed.
    sigset_t defaults, none;
    ::sigemptyset(&none);
    ::sigemptyset(&defaults);
    for (const int s : {SIGPIPE, SIGINT, SIGTERM, SIGHUP, SIGCHLD}) ::sigaddset(&defaults, s);
    ::posix_spawnattr_setsigdefault(&attr, &defaults);
    ::posix_spawnattr_setsigmask(&attr, &none);
    ::posix_spawnattr_setpgroup(&attr, 0);
    ::posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETPGROUP);

    std::vector<char*> argv{const_cast<char*>(program.c_str())};
    for (const auto& a : args) argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);
    pid_t pid = -1;
    const int rc = ::posix_spawn(&pid, program.c_str(), &files, &attr, argv.data(), environ);
    ::posix_spawn_file_actions_destroy(&files);
    ::posix_spawnattr_destroy(&attr);
    out_w.reset();
    err_w.reset();
    keep.reset();
    if (rc != 0) { result.error = std::strerror(rc); return result; }
    result.started = true;

    using Clock = std::chrono::steady_clock;
    Clock::time_point kill_at{};
    LineBuffer lines[2];
    Fd* const source[2] = {&out_r, &err_r};
    char buffer[16384];
    while (out_r.fd >= 0 || err_r.fd >= 0) {
        if (cancel && *cancel && !result.cancelled) {
            result.cancelled = true;
            ::kill(-pid, SIGTERM);
            kill_at = Clock::now() + std::chrono::seconds(2);
        }
        if (result.cancelled && Clock::now() >= kill_at) ::kill(-pid, SIGKILL);
        pollfd p[2] = {{out_r.fd, POLLIN, 0}, {err_r.fd, POLLIN, 0}}; // poll() skips negative descriptors
        if (::poll(p, 2, 50) < 0 && errno != EINTR) break;
        for (int i = 0; i < 2; ++i) {
            if (source[i]->fd < 0 || !p[i].revents) continue;
            const ssize_t n = ::read(source[i]->fd, buffer, sizeof buffer);
            if (n < 0 && errno == EINTR) continue;
            if (n <= 0) { lines[i].flush(on_line, i == 1); source[i]->reset(); continue; }
            lines[i].feed({buffer, size_t(n)}, on_line, i == 1);
        }
    }
    int status = 0;
    while (::waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    if (WIFEXITED(status)) result.exit_code = WEXITSTATUS(status);
    else if (WIFSIGNALED(status) && !result.cancelled) result.error = std::string("terminated by signal: ") + ::strsignal(WTERMSIG(status));
    return result;
}

ExtractLine parse_extract_line(std::string_view line) {
    ExtractLine out;
    constexpr std::string_view kClear = "\x1b[K";
    while (line.starts_with(kClear)) line.remove_prefix(kClear.size());
    if (line.starts_with(" - \"")) {
        const size_t end = line.rfind('"');
        if (end > 4) out.file = line.substr(4, end - 4);
    } else if (line.starts_with('[')) {
        const size_t pct = line.find('%'), open = line.rfind(']', pct);
        if (pct != line.npos && open != line.npos) {
            // strtod would honour a decimal comma from the locale.
            double value = 0;
            const auto text = line.substr(open + 1, pct - open - 1);
            const size_t start = text.find_first_not_of(' ');
            if (start != text.npos && std::from_chars(text.data() + start, text.data() + text.size(), value).ec == std::errc{})
                out.fraction = std::clamp(value / 100.0, 0.0, 1.0);
        }
    }
    return out;
}
} // namespace pc2::installer::detail
