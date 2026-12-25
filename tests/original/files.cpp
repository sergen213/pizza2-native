// Functions for files that only the original calls. Handles and folders are those of src/win32/files.cpp.
#include "system.h"
#include "win32/files.h"
#include <cerrno>
#include <ctime>
#include <sys/stat.h>
#include <unistd.h>

namespace fs = std::filesystem;
namespace pc2::win32 {
namespace {
constexpr uint32_t kNotFound = 2, kNoPath = 3, kNoAccess = 5, kNoHandle = 6, kGeneral = 31, kExists = 183;
uint32_t fail(uint32_t error) { set_last_error(error); return 0; }
addr g_create_file;
// The original writes C:\test.spr after the opening films, and would go on with a null FILE* without it.
uint32_t CreateFileA(const char* name, uint32_t access, uint32_t share, uint32_t security, uint32_t disposition, uint32_t flags, uint32_t like) {
    constexpr uint32_t kWrite = 0x40000000;
    static const addr own = guest::strdup("test.spr");
    const bool elsewhere = access == kWrite && name && name[0] && name[1] == ':' && host_path(name, true).empty();
    return call(g_create_file, {elsewhere ? own : to_guest(name), access, share, security, disposition, flags, like});
}
uint32_t SetEndOfFile(uint32_t h) { const auto f = file_place(h); return f && ::ftruncate(f->descriptor, off_t(f->position)) == 0; }
uint32_t FlushFileBuffers(uint32_t h) { const auto f = file_place(h); return f && ::fdatasync(f->descriptor) == 0; }
uint32_t GetFileType(uint32_t h) { return file_place(h) ? 1 : 0; }
uint32_t GetFileSize(uint32_t h, uint32_t* high) {
    const auto f = file_place(h);
    struct stat st;
    if (!f || fstat(f->descriptor, &st)) { set_last_error(kNoHandle); return ~0u; }
    if (high) *high = uint32_t(uint64_t(st.st_size) >> 32);
    return uint32_t(st.st_size);
}
uint32_t GetStdHandle(uint32_t) { return 0; }
uint32_t SetStdHandle(uint32_t, uint32_t) { return 1; }
uint32_t SetHandleCount(uint32_t n) { return n; }

bool is_in(const fs::path& file, const fs::path& folder) { return file.string().starts_with(folder.string() + "/"); }
uint32_t DeleteFileA(const char* name) {
    const fs::path file = host_path(name, false);
    if (file.empty()) return fail(kNotFound);
    if (!is_in(file, g_options.overlay_dir)) return fail(kNoAccess);
    return ::unlink(file.c_str()) == 0 || fail(kGeneral);
}
// The start of the program goes into the folder "Save", makes others in it and comes back. It does nothing else there.
std::string g_folder;           // empty, or with a backslash at its end
uint32_t CreateDirectoryA(const char* name, uint32_t) {
    const std::string path = g_folder + name;
    if (!host_path(path, false).empty()) return fail(kExists);
    const fs::path folder = host_path(path, true);
    if (folder.empty()) return fail(kNoPath);
    return ::mkdir(folder.c_str(), 0755) == 0 || fail(kGeneral);
}
uint32_t SetCurrentDirectoryA(const char* name) {
    if (std::string_view(name) == "..") { g_folder.clear(); return 1; }
    const fs::path folder = host_path(name, false);
    if (folder.empty() || !fs::is_directory(folder)) return fail(kNoPath);
    g_folder = name[0] && name[1] == ':' ? "" : std::string(name) + "\\";     // the only full path is that of the game
    return 1;
}
uint32_t give(std::string_view folder, char* out, uint32_t size) {
    if (size <= folder.size()) return uint32_t(folder.size() + 1);
    std::memcpy(out, folder.data(), folder.size());
    out[folder.size()] = 0;
    return uint32_t(folder.size());
}
uint32_t GetCurrentDirectoryA(uint32_t size, char* out) { return give(kGuestDir, out, size); }
uint32_t GetSystemDirectoryA(char* out, uint32_t size) { return give("C:\\WINDOWS\\SYSTEM32", out, size); }
uint32_t GetWindowsDirectoryA(char* out, uint32_t size) { return give("C:\\WINDOWS", out, size); }

struct SystemTime { uint16_t year, month, weekday, day, hour, minute, second, ms; };
constexpr uint64_t kUnixEpoch = 116444736000000000ULL;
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

void register_files() {
    constexpr const char* k = "kernel32";
    g_create_file = find_export(k, "CreateFileA");
    PC2_EXPORT(k, CreateFileA); PC2_EXPORT(k, SetEndOfFile); PC2_EXPORT(k, FlushFileBuffers); PC2_EXPORT(k, GetFileType); PC2_EXPORT(k, GetFileSize); PC2_EXPORT(k, GetStdHandle);
    PC2_EXPORT(k, SetStdHandle); PC2_EXPORT(k, SetHandleCount); PC2_EXPORT(k, DeleteFileA); PC2_EXPORT(k, CreateDirectoryA); PC2_EXPORT(k, SetCurrentDirectoryA);
    PC2_EXPORT(k, GetCurrentDirectoryA); PC2_EXPORT(k, GetSystemDirectoryA); PC2_EXPORT(k, GetWindowsDirectoryA); PC2_EXPORT(k, FileTimeToLocalFileTime); PC2_EXPORT(k, FileTimeToSystemTime);
}
} // namespace pc2::win32
