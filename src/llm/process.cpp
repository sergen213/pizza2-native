#include "llm/process.h"
#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <spawn.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include <utility>

extern char** environ;

namespace pc2::llm {
namespace fs = std::filesystem;
using clock = std::chrono::steady_clock;
namespace {
constexpr size_t kMostBytes = 4 << 20;
constexpr int kLookMs = 50;
constexpr std::chrono::milliseconds kGrace{250};

struct File {
    int fd = -1;
    ~File() { if (fd >= 0) ::close(fd); }
};
// False when nothing more will come.
bool read_some(int fd, std::string& to) {
    char part[16384];
    for (;;) {
        const ssize_t n = ::read(fd, part, sizeof part);
        if (n > 0) { to.append(part, size_t(n)); if (to.size() > kMostBytes) return true; continue; }
        if (n < 0 && errno == EINTR) continue;
        return n < 0 && errno == EAGAIN;
    }
}
bool has_exited(pid_t child) {                  // it stays a zombie, so that the number of its group is not used again
    siginfo_t info{};
    return ::waitid(P_PID, id_t(child), &info, WEXITED | WNOHANG | WNOWAIT) == 0 && info.si_pid == child;
}
std::vector<fs::path> folders() {
    std::vector<fs::path> out;
    const char* const image = std::getenv("APPDIR");
    if (const char* path = std::getenv("PATH"))
        for (std::string_view rest = path; !rest.empty();) {
            const auto one = rest.substr(0, rest.find(':'));
            rest.remove_prefix(std::min(rest.size(), one.size() + 1));
            if (one.starts_with('/') && !(image && *image && one.starts_with(image))) out.emplace_back(one);
        }
    if (const char* const home = std::getenv("HOME"); home && *home) {
        for (const char* p : {".local/bin", "bin", ".claude/local", ".npm-global/bin", ".bun/bin", ".volta/bin", ".cargo/bin", ".local/share/pnpm", ".local/share/mise/shims"}) out.push_back(fs::path(home) / p);
        std::error_code ec;
        for (const auto& node : fs::directory_iterator(fs::path(home) / ".nvm/versions/node", ec)) out.push_back(node.path() / "bin");
    }
    for (const char* p : {"/usr/local/bin", "/usr/bin", "/bin", "/snap/bin", "/home/linuxbrew/.linuxbrew/bin"}) out.emplace_back(p);
    return out;
}
} // namespace

Ran run(const std::vector<std::string>& command, const std::string& input, const fs::path& folder, const std::vector<std::string>& environment,
        std::chrono::milliseconds timeout, const std::atomic<bool>& cancelled) {
    Ran r;
    const auto fail = [&](int error) { r.end = Ran::End::NotStarted; r.err = std::strerror(error); return r; };
    File in{::memfd_create("question", MFD_CLOEXEC)}; // a file and not a pipe: nobody has to wait until it is read
    if (in.fd < 0) return fail(errno);
    for (size_t at = 0; at < input.size();) {
        const ssize_t n = ::write(in.fd, input.data() + at, input.size() - at);
        if (n < 0) return fail(errno);
        at += size_t(n);
    }
    ::lseek(in.fd, 0, SEEK_SET);
    int o[2], e[2];
    if (::pipe2(o, O_CLOEXEC)) return fail(errno);
    File out{o[0]}, out_end{o[1]};
    if (::pipe2(e, O_CLOEXEC)) return fail(errno);
    File err{e[0]}, err_end{e[1]};
    ::fcntl(out.fd, F_SETFL, O_NONBLOCK);
    ::fcntl(err.fd, F_SETFL, O_NONBLOCK);

    std::vector<char*> argv, envp;
    for (const auto& a : command) argv.push_back(const_cast<char*>(a.c_str()));
    for (const auto& v : environment) envp.push_back(const_cast<char*>(v.c_str()));
    argv.push_back(nullptr);
    envp.push_back(nullptr);
    posix_spawn_file_actions_t files;
    posix_spawnattr_t how;
    posix_spawn_file_actions_init(&files);
    posix_spawnattr_init(&how);
    posix_spawn_file_actions_adddup2(&files, in.fd, 0);
    posix_spawn_file_actions_adddup2(&files, out_end.fd, 1);
    posix_spawn_file_actions_adddup2(&files, err_end.fd, 2);
    posix_spawn_file_actions_addclosefrom_np(&files, 3);
    posix_spawn_file_actions_addchdir_np(&files, folder.c_str());
    sigset_t none, all;
    sigemptyset(&none);
    sigfillset(&all);
    posix_spawnattr_setsigmask(&how, &none);
    posix_spawnattr_setsigdefault(&how, &all);
    posix_spawnattr_setflags(&how, POSIX_SPAWN_SETSID | POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF);
    pid_t child = 0;
    const int error = ::posix_spawn(&child, command[0].c_str(), &files, &how, argv.data(), envp.data());
    posix_spawn_file_actions_destroy(&files);
    posix_spawnattr_destroy(&how);
    if (error) return fail(error);
    ::close(std::exchange(out_end.fd, -1));
    ::close(std::exchange(err_end.fd, -1));

    const auto end = clock::now() + timeout;
    pollfd both[] = {{out.fd, POLLIN, 0}, {err.fd, POLLIN, 0}};
    for (;;) {
        ::poll(both, 2, kLookMs);
        const bool gone = has_exited(child);    // before the last look, so that nothing is missed
        if (both[0].fd >= 0 && !read_some(out.fd, r.out)) both[0].fd = -1;
        if (both[1].fd >= 0 && !read_some(err.fd, r.err)) both[1].fd = -1;
        if (gone) break;
        if (r.out.size() > kMostBytes || r.err.size() > kMostBytes) { r.end = Ran::End::TooLong; break; }
        if (cancelled) { r.end = Ran::End::Cancelled; break; }
        if (clock::now() >= end) { r.end = Ran::End::Timeout; break; }
        if (both[0].fd < 0 && both[1].fd < 0) ::usleep(kLookMs * 1000);
    }
    if (r.end != Ran::End::Exited) {
        ::kill(-child, SIGTERM);
        for (const auto last = clock::now() + kGrace; clock::now() < last && !has_exited(child);) ::usleep(10'000);
    }
    ::kill(-child, SIGKILL);
    int status = 0;
    while (::waitpid(child, &status, 0) < 0 && errno == EINTR) {}
    r.code = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
    return r;
}

fs::path find_program(const std::string& name) {
    if (name.starts_with('/')) return ::access(name.c_str(), X_OK) == 0 ? fs::path(name) : fs::path();
    if (name.empty() || name.contains('/')) return {};
    std::error_code ec;
    for (const auto& f : folders()) if (const auto p = f / name; fs::is_regular_file(p, ec) && ::access(p.c_str(), X_OK) == 0) return p;
    return {};
}
std::vector<std::string> environment_for(const fs::path& program) {
    std::vector<std::string> out;
    for (char** v = environ; *v; ++v) {
        const std::string_view line = *v, name = line.substr(0, line.find('='));
        if (std::ranges::contains(std::initializer_list<std::string_view>{"PATH", "LD_LIBRARY_PATH", "LD_PRELOAD", "APPDIR", "APPIMAGE", "ARGV0", "OWD", "CLAUDECODE"}, name)) continue;
        if (std::ranges::any_of(std::initializer_list<std::string_view>{"QT_", "QML", "PC2_", "SDL_"}, [&](std::string_view p) { return name.starts_with(p); })) continue;
        out.emplace_back(line);
    }
    std::string path = "PATH=" + program.parent_path().string(); // programs of node look for it beside them
    for (const auto& f : folders()) path += ":" + f.string();
    out.push_back(std::move(path));
    return out;
}
std::vector<std::string> words_of(std::string_view line) {
    std::vector<std::string> out;
    std::string word;
    bool any = false;
    char quote = 0;
    for (const char c : line) {
        if (quote) { if (c == quote) quote = 0; else word += c; }
        else if (c == '"' || c == '\'') { quote = c; any = true; }
        else if (c == ' ' || c == '\t') { if (any || !word.empty()) out.push_back(std::move(word)); word.clear(); any = false; }
        else word += c;
    }
    if (any || !word.empty()) out.push_back(std::move(word));
    return out;
}
} // namespace pc2::llm
