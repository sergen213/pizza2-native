// The game's drive. Reads fall through from the writable overlay (saves, configuration) to the read-only installation;
// every write goes to the overlay, so an original installation is never modified.
#include "win32/files.h"
#include "win32/internal.h"
#include <algorithm>
#include <atomic>
#include <cerrno>
#include <deque>
#include <fcntl.h>
#include <fnmatch.h>
#include <map>
#include <mutex>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#include <vector>
#include "core/paths.h"

namespace fs = std::filesystem;
namespace pc2::win32 {
namespace {
std::mutex g_cwd_mutex;
std::string g_cwd; // relative to the game directory, backslashes, no leading or trailing separator

// Guest path to a normalised path relative to the game directory; false when it is on another drive or above it.
bool normalise(std::string_view in, std::string& out) {
    std::vector<std::string> parts;
    const auto push = [&](std::string_view p) {
        for (size_t i = 0; i <= p.size();) {
            const size_t e = std::min(p.find_first_of("\\/", i), p.size());
            const auto s = p.substr(i, e - i);
            i = e + 1;
            if (s.empty() || s == ".") continue;
            if (s == "..") { if (parts.empty()) return false; parts.pop_back(); }
            else parts.emplace_back(s);
        }
        return true;
    };
    constexpr std::string_view root = "C:\\PizzaConnection2";
    if (in.empty()) return false;
    if (in.size() >= 2 && in[1] == ':') {
        if (in.size() < root.size() || strncasecmp(in.data(), root.data(), root.size()) != 0) return false;
        in.remove_prefix(root.size());
        if (!in.empty() && in[0] != '\\' && in[0] != '/') return false;
    } else if (in[0] == '\\' || in[0] == '/') return false;
    else { std::lock_guard l(g_cwd_mutex); push(g_cwd); }
    if (!push(in)) return false;
    out.clear();
    for (const auto& p : parts) { if (!out.empty()) out += '\\'; out += to_utf8(p); }
    return true;
}
std::optional<fs::path> existing(const std::string& rel) {
    if (auto p = resolve_nocase(g_options.overlay_dir, rel)) return p;
    return resolve_nocase(g_options.game_dir, rel);
}
// Overlay path for writing; creates parents that exist in the merged view.
std::optional<fs::path> writable(const std::string& rel) {
    if (auto p = resolve_nocase(g_options.overlay_dir, rel, true)) return p;
    const auto cut = rel.rfind('\\');
    if (cut == rel.npos) return std::nullopt;
    const std::string parent = rel.substr(0, cut);
    const auto real = existing(parent);
    if (!real || !fs::is_directory(*real)) return std::nullopt;
    // One level at a time: a level that exists under another spelling must not get a second directory.
    for (size_t end = parent.find('\\');; end = parent.find('\\', end + 1)) {
        std::error_code ec;
        if (const auto level = resolve_nocase(g_options.overlay_dir, parent.substr(0, end), true)) fs::create_directory(*level, ec);
        if (end == parent.npos) break;
    }
    return resolve_nocase(g_options.overlay_dir, rel, true);
}
uint32_t win_error(int e) {
    switch (e) {
    case ENOENT: return 2; case ENOTDIR: return 3; case EACCES: case EPERM: case EROFS: return 5; case EEXIST: return 80; case ENOSPC: return 112; default: return 31;
    }
}
bool fail(uint32_t e) { set_last_error(e); return false; }

std::atomic<CommitCheck> g_commit_check{nullptr};

fs::path partial_name(const fs::path& target) { return target.parent_path() / ("." + target.filename().string() + ".tmp"); }
bool is_save(const std::string& rel) { return rel.size() > 5 && strncasecmp(rel.c_str(), "save\\", 5) == 0; }

class FileObject final : public Object {
public:
    explicit FileObject(int f, std::string n, fs::path t = {}) : fd(f), name(std::move(n)), target(std::move(t)) {}
    ~FileObject() override {
        if (!target.empty()) commit();
        else if (fd >= 0) ::close(fd);
    }
    int fd;
    std::string name;
    fs::path target;             // replaced on close by the temporary file behind fd
    bool failed = false;
private:
    void commit() {
        const fs::path partial = partial_name(target);
        std::string why;
        std::error_code ec;
        bool ok = !failed;
        if (!ok) why = "writing failed";
        if (::fsync(fd) != 0 && ok) { ok = false; why = std::strerror(errno); }
        if (::close(fd) != 0 && ok) { ok = false; why = std::strerror(errno); }
        if (const auto check = g_commit_check.load(); ok && check) ok = check(name, partial, why);
        if (ok) {
            // The previous generation stays as <name>.bak; the link keeps the old file in place until the rename.
            const fs::path backup = target.string() + ".bak";
            if (fs::exists(target, ec)) {
                fs::remove(backup, ec);
                fs::create_hard_link(target, backup, ec);
                if (ec) fs::copy_file(target, backup, fs::copy_options::overwrite_existing, ec); // no links on FAT
                if (ec) log::warn(Cat::Filesystem, "no backup of {}: {}", target.string(), ec.message());
            }
            fs::rename(partial, target, ec);
            if (ec) { ok = false; why = ec.message(); }
        }
        if (!ok) {
            fs::remove(partial, ec);
            log::error(Cat::Filesystem, "{} was not saved: {}", target.string(), why);
            g_host->message_box("The file could not be saved: " + target.filename().string() + "\n" + why + "\nThe previous version was kept.", "Pizza Connection 2", 0x10);
            return;
        }
        if (const int d = ::open(target.parent_path().c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC); d >= 0) { ::fsync(d); ::close(d); }
        log::info(Cat::Filesystem, "saved {}", target.string());
    }
};

uint32_t CreateFileA(const char* name, uint32_t access, uint32_t, uint32_t, uint32_t disposition, uint32_t, uint32_t) {
    std::string rel;
    if (!name || !normalise(name, rel)) {
        // The game dumps C:\test.spr after the intro and would write through a null FILE*. Swallow such output.
        if (name && name[0] && access == 0x40000000) return handles().add(new FileObject(::open("/dev/null", O_WRONLY | O_CLOEXEC), name));
        set_last_error(3);
        return kInvalidHandle;
    }
    const bool write = access & 0x40000000 || disposition != 3;
    auto real = existing(rel);
    if (real && fs::is_directory(*real)) { set_last_error(5); return kInvalidHandle; }
    int flags = O_CLOEXEC | (access & 0x40000000 ? (access & 0x80000000 ? O_RDWR : O_WRONLY) : O_RDONLY);
    fs::path path, final_path;
    if (write) {
        // 1 CREATE_NEW, 2 CREATE_ALWAYS, 3 OPEN_EXISTING, 4 OPEN_ALWAYS, 5 TRUNCATE_EXISTING
        if (disposition == 1 && real) { set_last_error(80); return kInvalidHandle; }
        if ((disposition == 3 || disposition == 5) && !real) { set_last_error(2); return kInvalidHandle; }
        const auto target = writable(rel);
        if (!target) { set_last_error(3); return kInvalidHandle; }
        std::error_code ec;
        if (real && *real != *target && disposition != 2 && disposition != 5) fs::copy_file(*real, *target, ec); // copy up
        path = *target;
        if (is_save(rel) && (disposition == 2 || disposition == 5)) { final_path = path; path = partial_name(path); }
        flags |= disposition == 3 || (disposition == 5 && final_path.empty()) ? 0 : O_CREAT;
        if (disposition == 2 || disposition == 5) flags |= O_TRUNC;
    } else {
        if (!real) { set_last_error(2); log::debug(Cat::Filesystem, "not found: {}", to_utf8(name)); return kInvalidHandle; }
        path = *real;
    }
    const int fd = ::open(path.c_str(), flags, 0644);
    if (fd < 0) { set_last_error(win_error(errno)); log::warn(Cat::Filesystem, "cannot open {}: {}", path.string(), std::strerror(errno)); return kInvalidHandle; }
    set_last_error(disposition == 2 || disposition == 4 ? (real ? 183 : 0) : 0);
    log::debug(Cat::Filesystem, "open {} {}", write ? "rw" : "r", path.string());
    return handles().add(new FileObject(fd, rel, std::move(final_path)));
}
uint32_t ReadFile(uint32_t h, void* buffer, uint32_t n, uint32_t* done, uint32_t) {
    auto f = handles().as<FileObject>(h);
    if (done) *done = 0;
    if (!f) return fail(6);
    uint32_t total = 0;
    while (total < n) {
        const ssize_t r = ::read(f->fd, static_cast<char*>(buffer) + total, n - total);
        if (r < 0) { if (errno == EINTR) continue; return fail(win_error(errno)); }
        if (!r) break;
        total += uint32_t(r);
    }
    if (done) *done = total;
    return 1;
}
uint32_t WriteFile(uint32_t h, const void* buffer, uint32_t n, uint32_t* done, uint32_t) {
    auto f = handles().as<FileObject>(h);
    if (done) *done = 0;
    if (!f) return fail(6);
    uint32_t total = 0;
    while (total < n) {
        const ssize_t r = ::write(f->fd, static_cast<const char*>(buffer) + total, n - total);
        if (r < 0) { if (errno == EINTR) continue; f->failed = true; log::error(Cat::Filesystem, "write {}: {}", f->name, std::strerror(errno)); return fail(win_error(errno)); }
        total += uint32_t(r);
    }
    if (done) *done = total;
    return 1;
}
uint32_t SetFilePointer(uint32_t h, int32_t low, int32_t* high, uint32_t method) {
    auto f = handles().as<FileObject>(h);
    if (!f) { set_last_error(6); return ~0u; }
    const int64_t off = high ? (int64_t(*high) << 32) | uint32_t(low) : low;
    const int64_t r = ::lseek(f->fd, off, method == 0 ? SEEK_SET : method == 1 ? SEEK_CUR : SEEK_END);
    if (r < 0) { set_last_error(131); return ~0u; }
    if (high) *high = int32_t(r >> 32);
    set_last_error(0);
    return uint32_t(r);
}
uint32_t SetEndOfFile(uint32_t h) { auto f = handles().as<FileObject>(h); return f && ::ftruncate(f->fd, ::lseek(f->fd, 0, SEEK_CUR)) == 0; }
uint32_t FlushFileBuffers(uint32_t h) { auto f = handles().as<FileObject>(h); return f && ::fdatasync(f->fd) == 0; }
uint32_t GetFileType(uint32_t h) { auto f = handles().as<FileObject>(h); return f ? 1 : 0; }
uint32_t GetFileSize(uint32_t h, uint32_t* high) {
    auto f = handles().as<FileObject>(h);
    struct stat st;
    if (!f || fstat(f->fd, &st)) { set_last_error(6); return ~0u; }
    if (high) *high = uint32_t(uint64_t(st.st_size) >> 32);
    return uint32_t(st.st_size);
}
uint32_t GetStdHandle(uint32_t) { return 0; }
uint32_t SetStdHandle(uint32_t, uint32_t) { return 1; }
uint32_t SetHandleCount(uint32_t n) { return n; }

uint32_t attributes(const struct stat& st) { return S_ISDIR(st.st_mode) ? 0x10 : 0x20; }
uint32_t GetFileAttributesA(const char* name) {
    std::string rel;
    struct stat st;
    if (name && normalise(name, rel))
        if (const auto p = existing(rel); p && ::stat(p->c_str(), &st) == 0) return attributes(st);
    set_last_error(2);
    return ~0u;
}
uint32_t SetFileAttributesA(const char* name, uint32_t) { return GetFileAttributesA(name) != ~0u; }
uint32_t DeleteFileA(const char* name) {
    std::string rel;
    if (!normalise(name, rel)) return fail(3);
    const auto p = resolve_nocase(g_options.overlay_dir, rel);
    if (!p) return fail(existing(rel) ? 5 : 2);
    if (::unlink(p->c_str()) != 0) return fail(win_error(errno));
    return 1;
}
uint32_t CreateDirectoryA(const char* name, uint32_t) {
    std::string rel;
    if (!normalise(name, rel)) return fail(3);
    if (existing(rel)) return fail(183);
    const auto p = writable(rel);
    if (!p) return fail(3);
    if (::mkdir(p->c_str(), 0755) != 0) return fail(win_error(errno));
    return 1;
}
uint32_t SetCurrentDirectoryA(const char* name) {
    std::string rel;
    if (!normalise(name, rel)) return fail(3);
    const auto p = existing(rel);
    if (!p || !fs::is_directory(*p)) return fail(3);
    std::lock_guard l(g_cwd_mutex);
    g_cwd = to_cp1252(rel);
    return 1;
}
uint32_t GetCurrentDirectoryA(uint32_t size, char* out) {
    std::lock_guard l(g_cwd_mutex);
    const std::string s = g_cwd.empty() ? kGuestDir : std::string(kGuestDir) + "\\" + g_cwd;
    if (size <= s.size()) return uint32_t(s.size() + 1);
    std::memcpy(out, s.c_str(), s.size() + 1);
    return uint32_t(s.size());
}
uint32_t GetSystemDirectoryA(char* out, uint32_t n) { constexpr std::string_view s = "C:\\WINDOWS\\SYSTEM32"; if (n > s.size()) std::memcpy(out, s.data(), s.size() + 1); return uint32_t(s.size()); }
uint32_t GetWindowsDirectoryA(char* out, uint32_t n) { constexpr std::string_view s = "C:\\WINDOWS"; if (n > s.size()) std::memcpy(out, s.data(), s.size() + 1); return uint32_t(s.size()); }

#pragma pack(push, 1)
struct FindData { uint32_t attributes; uint64_t created, accessed, written; uint32_t size_high, size_low, reserved[2]; char name[260], alternate[14]; };
struct SystemTime { uint16_t year, month, weekday, day, hour, minute, second, ms; };
#pragma pack(pop)
static_assert(sizeof(FindData) == 318);
constexpr uint64_t kUnixEpoch = 116444736000000000ULL;

class FindObject final : public Object { public: std::deque<std::pair<std::string, struct stat>> entries; };
void next_entry(FindObject& f, FindData* out) {
    const auto [name, st] = f.entries.front();
    f.entries.pop_front();
    std::memset(out, 0, sizeof *out);
    out->attributes = attributes(st);
    const auto time = [](const timespec& t) { return kUnixEpoch + uint64_t(t.tv_sec) * 10'000'000 + uint64_t(t.tv_nsec) / 100; };
    out->created = out->written = time(st.st_mtim);
    out->accessed = time(st.st_atim);
    out->size_low = uint32_t(st.st_size); out->size_high = uint32_t(uint64_t(st.st_size) >> 32);
    std::strncpy(out->name, name.c_str(), sizeof out->name - 1);
}
uint32_t FindFirstFileA(const char* pattern, FindData* out) {
    std::string rel;
    if (!normalise(pattern, rel)) { set_last_error(3); return kInvalidHandle; }
    const auto cut = rel.rfind('\\');
    const std::string dir = cut == rel.npos ? "" : rel.substr(0, cut);
    std::string mask = cut == rel.npos ? rel : rel.substr(cut + 1);
    if (mask == "*.*") mask = "*";
    auto* found = new FindObject;
    struct Less { bool operator()(const std::string& a, const std::string& b) const { return strcasecmp(a.c_str(), b.c_str()) < 0; } };
    std::map<std::string, struct stat, Less> merged; // NTFS lists in name order; the overlay wins
    const bool wild = mask.find_first_of("*?") != mask.npos;
    for (const auto& root : {g_options.overlay_dir, g_options.game_dir}) {
        const auto d = resolve_nocase(root, dir);
        std::error_code ec;
        if (!d) continue;
        for (fs::directory_iterator it(*d, ec), end; !ec && it != end; it.increment(ec)) {
            const std::string name = to_cp1252(it->path().filename().string());
            struct stat st;
            if (fnmatch(to_cp1252(mask).c_str(), name.c_str(), FNM_CASEFOLD | FNM_NOESCAPE) == 0 && ::stat(it->path().c_str(), &st) == 0) merged.try_emplace(name, st);
        }
        if (wild && mask == "*" && !dir.empty())
            for (const char* dot : {".", ".."}) { struct stat st; if (::stat(d->c_str(), &st) == 0) merged.try_emplace(dot, st); }
    }
    for (auto& e : merged) found->entries.push_back(e);
    if (found->entries.empty()) { found->release(); set_last_error(2); return kInvalidHandle; }
    next_entry(*found, out);
    return handles().add(found);
}
uint32_t FindNextFileA(uint32_t h, FindData* out) {
    auto f = handles().as<FindObject>(h);
    if (!f) return fail(6);
    if (f->entries.empty()) return fail(18);
    next_entry(*f.p, out);
    return 1;
}
uint32_t FindClose(uint32_t h) { return handles().close(h); }
uint32_t FileTimeToLocalFileTime(const uint64_t* in, uint64_t* out) {
    const time_t t = time_t((*in - kUnixEpoch) / 10'000'000);
    tm v; localtime_r(&t, &v);
    *out = *in + uint64_t(int64_t(v.tm_gmtoff) * 10'000'000);
    return 1;
}
uint32_t FileTimeToSystemTime(const uint64_t* in, SystemTime* s) {
    const time_t t = time_t((*in - kUnixEpoch) / 10'000'000);
    tm v; gmtime_r(&t, &v);
    *s = {uint16_t(v.tm_year + 1900), uint16_t(v.tm_mon + 1), uint16_t(v.tm_wday), uint16_t(v.tm_mday), uint16_t(v.tm_hour), uint16_t(v.tm_min), uint16_t(v.tm_sec), uint16_t(*in / 10'000 % 1000)};
    return 1;
}
} // namespace

std::optional<FilePlace> file_place(uint32_t handle) {
    const auto f = handles().as<FileObject>(handle);
    const off_t at = f ? ::lseek(f->fd, 0, SEEK_CUR) : -1;
    if (at < 0) return {};
    return FilePlace{f->fd, uint64_t(at)};
}
void set_commit_check(CommitCheck check) { g_commit_check = check; }
void remove_partial_saves() {
    const auto save = resolve_nocase(g_options.overlay_dir, "save");
    std::error_code ec;
    if (!save) return;
    std::vector<fs::path> partial;
    for (fs::recursive_directory_iterator it(*save, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = it->path().filename().string();
        if (name.starts_with('.') && name.ends_with(".tmp")) partial.push_back(it->path());
    }
    for (const auto& p : partial) { log::warn(Cat::Filesystem, "removing unfinished save {}", p.string()); fs::remove(p, ec); }
}

fs::path host_path(std::string_view guest, bool for_write) {
    std::string rel;
    if (!normalise(guest, rel)) return {};
    const auto p = for_write ? writable(rel) : existing(rel);
    return p ? *p : fs::path{};
}

void register_files() {
    constexpr const char* k = "kernel32";
    PC2_EXPORT(k, CreateFileA); PC2_EXPORT(k, ReadFile); PC2_EXPORT(k, WriteFile); PC2_EXPORT(k, SetFilePointer); PC2_EXPORT(k, SetEndOfFile);
    PC2_EXPORT(k, FlushFileBuffers); PC2_EXPORT(k, GetFileType); PC2_EXPORT(k, GetFileSize); PC2_EXPORT(k, GetStdHandle); PC2_EXPORT(k, SetStdHandle); PC2_EXPORT(k, SetHandleCount);
    PC2_EXPORT(k, GetFileAttributesA); PC2_EXPORT(k, SetFileAttributesA); PC2_EXPORT(k, DeleteFileA); PC2_EXPORT(k, CreateDirectoryA);
    PC2_EXPORT(k, SetCurrentDirectoryA); PC2_EXPORT(k, GetCurrentDirectoryA); PC2_EXPORT(k, GetSystemDirectoryA); PC2_EXPORT(k, GetWindowsDirectoryA);
    PC2_EXPORT(k, FindFirstFileA); PC2_EXPORT(k, FindNextFileA); PC2_EXPORT(k, FindClose);
    PC2_EXPORT(k, FileTimeToLocalFileTime); PC2_EXPORT(k, FileTimeToSystemTime);
}
} // namespace pc2::win32
