#include "installer/art_pack.h"
#include <algorithm>
#include <array>
#include <cerrno>
#include <charconv>
#include <cstring>
#include <fcntl.h>
#include <format>
#include <nlohmann/json.hpp>
#include <set>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#include "installer/staging.h"

namespace pc2::installer {
namespace detail {
namespace {
using json = nlohmann::json;
constexpr uint64_t kBlock = 512;                    // of the archive
constexpr uint64_t kLargestIndex = 64u << 20;       // the first pack has 1 MB
constexpr std::string_view kIndex = "index.json", kArt = "art", kWaiting = "art.new";
constexpr std::string_view kGameLock = "art.lock", kWorkLock = "art-install.lock";

struct File {
    int fd;
    ~File() { if (fd >= 0) ::close(fd); }
};
struct Entry { std::string path; uint64_t at, size; };

Failure refused(std::string_view why) { return {Error::InvalidData, std::format("This art pack cannot be used: {}.", why)}; }
Failure damaged() { return {Error::InvalidData, "The art pack is incomplete or damaged. Download it again."}; }
Failure not_written(const fs::path& p, int error) {
    if (error == ENOSPC || error == EDQUOT) return {Error::NoSpace, "The disk is full."};
    return {Error::Io, std::format("\"{}\" could not be written: {}.", p.string(), std::strerror(error))};
}

MaybeFailure read_at(int fd, char* out, size_t size, uint64_t at) {
    while (size) {
        const ssize_t n = ::pread(fd, out, size, off_t(at));
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) return Failure{Error::Io, std::format("The art pack cannot be read: {}.", std::strerror(errno))};
        if (n == 0) return damaged();
        out += n; size -= size_t(n); at += uint64_t(n);
    }
    return std::nullopt;
}

using Header = std::array<char, kBlock>;
std::string_view text(const Header& h, size_t at, size_t size) {
    const std::string_view s(h.data() + at, size);
    return s.substr(0, s.find('\0'));
}
std::optional<uint64_t> octal(std::string_view s) {
    uint64_t v = 0;
    const char* const end = s.data() + s.size();
    const auto [p, ec] = std::from_chars(s.data(), end, v, 8);
    if (ec != std::errc{} || (p != end && *p != ' ')) return std::nullopt;
    return v;
}
bool empty(const Header& h) { return std::ranges::all_of(h, [](char c) { return c == 0; }); }
bool checksum_is_right(const Header& h) {
    uint64_t sum = 8 * ' ';                         // the checksum itself counts as spaces
    for (size_t i = 0; i < h.size(); ++i) if (i < 148 || i >= 156) sum += uint8_t(h[i]);
    return octal(text(h, 148, 8)) == sum;
}

// Reads all headers. An archive that passes has nothing but regular files with safe and different names.
MaybeFailure list(int fd, uint64_t file_size, std::vector<Entry>& out, const std::atomic<bool>& cancel) {
    std::set<std::string> files, folders;
    Header h;
    uint64_t at = 0;
    const auto next = [&]() -> MaybeFailure {
        if (cancel) return cancelled();
        auto f = read_at(fd, h.data(), h.size(), at);
        at += kBlock;
        return f;
    };
    for (;;) {
        if (auto f = next()) return f;
        if (empty(h)) break;
        if (std::string_view(h.data() + 257, 8) != std::string_view("ustar\00000", 8)) return refused("it is not a ustar archive");
        if (!checksum_is_right(h)) return damaged();
        if (h[156] != '0') return refused("it contains something other than regular files");
        const auto size = octal(text(h, 124, 12));
        if (!size) return damaged();
        const auto prefix = text(h, 345, 155), name = text(h, 0, 100);
        std::string path = prefix.empty() ? std::string(name) : std::format("{}/{}", prefix, name);
        if (!is_safe_relative(path)) return refused("it contains an unsafe file name");
        bool twice = folders.contains(path) || !files.insert(path).second;
        for (size_t slash = path.find('/'); slash != path.npos; slash = path.find('/', slash + 1)) {
            const std::string folder = path.substr(0, slash);
            twice = twice || files.contains(folder);
            folders.insert(folder);
        }
        if (twice) return refused(std::format("it contains \"{}\" twice", path));
        if (*size > file_size - at) return damaged();
        out.push_back({std::move(path), at, *size});
        at += (*size + kBlock - 1) / kBlock * kBlock;
    }
    // Two empty blocks end the archive; more of them may fill it up.
    do {
        if (auto f = next()) return f;
        if (!empty(h)) return refused("it goes on after its end");
    } while (at < file_size);
    return std::nullopt;
}

std::optional<uint64_t> pack_number(const json& index) {
    const auto it = index.is_object() ? index.find("pack") : index.end();
    return it != index.end() && it->is_number_unsigned() ? std::optional(it->get<uint64_t>()) : std::nullopt;
}

MaybeFailure read_index(int fd, const std::vector<Entry>& entries, json& out) {
    const auto it = std::ranges::find(entries, kIndex, &Entry::path);
    if (it == entries.end() || it->size > kLargestIndex) return refused("it has no usable index.json");
    std::string content(it->size, '\0');
    if (auto f = read_at(fd, content.data(), content.size(), it->at)) return f;
    out = json::parse(content, nullptr, false);
    if (!out.is_object()) return refused("its index.json is not valid");
    if (const auto schema = out.find("schema"); schema == out.end() || *schema != 1) return refused("it was made for another version of this program");
    return std::nullopt;
}

MaybeFailure check_known(const fs::path& archive, uint64_t file_size, const ArtPack& known, const ProgressFn& progress, const std::atomic<bool>& cancel) {
    if (file_size != known.bytes) return damaged();
    uint64_t done = 0;
    const auto hash = hash_file(archive, &cancel, [&](uint64_t n) {
        done += n;
        if (progress) progress({Stage::Inspect, std::min(1.0, double(done) / double(file_size)), archive.filename().string()});
    });
    if (!hash) return errno == ECANCELED ? cancelled() : Failure{Error::Io, std::format("The art pack cannot be read: {}.", std::strerror(errno))};
    if (hash->digest != known.sha256) return damaged();
    return std::nullopt;
}

MaybeFailure unpack(int in, const std::vector<Entry>& entries, const fs::path& to, const ProgressFn& progress, const std::atomic<bool>& cancel) {
    constexpr size_t kChunk = 1u << 20;
    const auto buffer = std::make_unique_for_overwrite<char[]>(kChunk);
    uint64_t total = 0, done = 0;
    for (const auto& e : entries) total += e.size;
    for (const auto& e : entries) {
        const fs::path target = to / e.path;
        std::error_code ec;
        fs::create_directories(target.parent_path(), ec);
        if (ec) return not_written(target, ec.value());
        const File out{::open(target.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC, 0644)};
        if (out.fd < 0) return not_written(target, errno);
        for (uint64_t at = 0; at < e.size;) {
            if (cancel) return cancelled();
            const size_t size = size_t(std::min<uint64_t>(kChunk, e.size - at));
            if (auto f = read_at(in, buffer.get(), size, e.at + at)) return f;
            for (size_t written = 0; written < size;) {
                const ssize_t n = ::write(out.fd, buffer.get() + written, size - written);
                if (n < 0 && errno == EINTR) continue;
                if (n < 0) return not_written(target, errno);
                written += size_t(n);
            }
            at += size;
            done += size;
            if (progress) progress({Stage::Extract, double(done) / double(total), e.path});
        }
    }
    return std::nullopt;
}

int open_lock(const Paths& paths, std::string_view name) {
    std::error_code ec;
    fs::create_directories(paths.data, ec);
    return ::open((paths.data / name).c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0644);
}
// False only when somebody else has it: some file systems have no locks.
bool take(int fd, int how) { return fd < 0 || ::flock(fd, how | LOCK_NB) == 0 || errno != EWOULDBLOCK; }

Result busy() { return {Error::Busy, "The enhanced pictures are already being downloaded or installed by another program.", {}}; }
Result game_running() { return {Error::GameRunning, "The game is running and uses the pictures that are installed. Close it first.", {}}; }
Result kept_own(const Paths& paths) {
    return {Error::AlreadyImported, std::format("\"{}\" contains pictures that are not from a pack of this program. They are only replaced if you agree.", (paths.data / kArt).string()), {}};
}

Result unpack_impl(const Paths& paths, const fs::path& archive, bool replace_own, const ProgressFn& progress, const std::atomic<bool>& cancel, const ArtPack& known, ImportLog& log) {
    if (progress) progress({Stage::Inspect, 0, {}});
    std::error_code ec;
    if (!fs::is_regular_file(archive, ec)) return {Error::NotFound, std::format("\"{}\" is not a file.", archive.string()), {}};
    const File in{::open(archive.c_str(), O_RDONLY | O_CLOEXEC)};
    struct stat st{};
    if (in.fd < 0 || ::fstat(in.fd, &st) != 0) return {Error::Io, std::format("The art pack cannot be read: {}.", std::strerror(errno)), {}};
    const uint64_t file_size = uint64_t(st.st_size);

    std::vector<Entry> entries;
    json index;
    if (auto f = list(in.fd, file_size, entries, cancel)) return fail(std::move(*f));
    if (auto f = read_index(in.fd, entries, index)) return fail(std::move(*f));
    const auto number = pack_number(index);
    log.line(std::format("{}: {} bytes, {} files, pack {}", archive.string(), file_size, entries.size(), number ? std::to_string(*number) : "without a number"));

    remove_stale_below(paths.data);                 // may also bring back an art folder
    if (!replace_own && has_own_art(paths)) return kept_own(paths);

    if (progress) progress({Stage::CheckSpace, 0, {}});
    uint64_t need = kHeadroom;
    for (const auto& e : entries) need += (e.size + 4095) / 4096 * 4096;
    if (auto f = check_space(paths.data, need, log)) return fail(std::move(*f));
    if (number == known.number)
        if (auto f = check_known(archive, file_size, known, progress, cancel)) return fail(std::move(*f));

    std::string error;
    const auto staging = Staging::create(paths.data, error);
    if (!staging) return {Error::Io, error, {}};
    if (auto f = unpack(in.fd, entries, staging->content(), progress, cancel)) return fail(std::move(*f));
    if (progress) progress({Stage::Commit, 0, {}});
    if (::syncfs(staging->lock_fd()) != 0) return fail(not_written(staging->content(), errno)); // thousands of files: much faster than one by one
    if (cancel) return fail(cancelled());
    if (auto f = staging->replace(kWaiting, staging->content())) return fail(std::move(*f));
    log.line("unpacked");
    return {};
}

// What goes away is deleted after the game's lock is free again.
Result place_impl(const Paths& paths, bool replace_own, ImportLog& log) {
    if (!art_waits(paths)) return {};               // another launcher was faster
    std::string error;
    const auto staging = Staging::create(paths.data, error);
    if (!staging) return {Error::Io, error, {}};
    const File lock{open_lock(paths, kGameLock)};
    if (!take(lock.fd, LOCK_EX)) return game_running();
    if (!replace_own && has_own_art(paths)) return kept_own(paths);
    if (auto f = staging->replace(kArt, paths.data / kWaiting)) return fail(std::move(*f));
    log.line("installed");
    return {};
}
} // namespace
} // namespace detail

std::optional<uint64_t> installed_pack(const Paths& paths) {
    const std::filesystem::path art = paths.data / detail::kArt;
    std::error_code ec;
    if (!std::filesystem::is_directory(std::filesystem::symlink_status(art, ec))) return std::nullopt; // a link leads to a pack that is being made
    std::ifstream in(art / detail::kIndex);
    return detail::pack_number(detail::json::parse(in, nullptr, false));
}

bool has_own_art(const Paths& paths) {
    const std::filesystem::path art = paths.data / detail::kArt;
    std::error_code ec;
    const auto status = std::filesystem::symlink_status(art, ec);
    if (!std::filesystem::exists(status) || (std::filesystem::is_directory(status) && std::filesystem::is_empty(art, ec))) return false;
    return !installed_pack(paths);
}

uint64_t art_bytes(const Paths& paths) {
    uint64_t sum = 0;
    std::error_code ec, ignored;
    for (std::filesystem::recursive_directory_iterator it(paths.data / detail::kArt, ec), end; !ec && it != end; it.increment(ec))
        if (it->is_regular_file(ignored)) sum += it->file_size(ignored);
    return sum;
}

bool use_art(const Paths& paths) {
    std::error_code ec;
    const auto index = paths.data / detail::kArt / detail::kIndex;
    int fd = ::open((paths.data / detail::kGameLock).c_str(), O_RDWR | O_CLOEXEC);
    if (fd < 0 && std::filesystem::exists(index, ec)) fd = detail::open_lock(paths, detail::kGameLock);
    if (fd >= 0) ::flock(fd, LOCK_SH);              // waits only for the moment in which a pack is being replaced
    if (std::filesystem::exists(index, ec)) return true;
    if (fd >= 0) ::close(fd);
    return false;
}

bool art_in_use(const Paths& paths) {
    const detail::File lock{::open((paths.data / detail::kGameLock).c_str(), O_RDWR | O_CLOEXEC)};
    return !detail::take(lock.fd, LOCK_EX);
}

ArtWork::ArtWork(const Paths& paths) : fd_(detail::open_lock(paths, detail::kWorkLock)), mine_(detail::take(fd_, LOCK_EX)) {}
ArtWork::~ArtWork() { if (fd_ >= 0) ::close(fd_); }

bool art_waits(const Paths& paths) {
    std::error_code ec;
    return std::filesystem::is_directory(paths.data / detail::kWaiting, ec);
}

Result remove_art(const ArtWork& work, const Paths& paths) {
    if (!work) return detail::busy();
    return detail::guarded(paths, "art", {}, [&](auto& log) -> Result {
        std::string error;
        const auto staging = detail::Staging::create(paths.data, error);
        if (!staging) return {Error::Io, error, {}};
        const detail::File lock{detail::open_lock(paths, detail::kGameLock)};
        if (!detail::take(lock.fd, LOCK_EX)) return detail::game_running();
        if (!installed_pack(paths)) return {Error::NotFound, "No pack of this program is installed.", {}};
        std::error_code ec;                         // in one step, and the rest goes with the staging directory
        std::filesystem::rename(paths.data / detail::kArt, staging->content(), ec);
        if (ec) return {Error::Io, std::format("The enhanced pictures could not be removed: {}.", ec.message()), {}};
        log.line("removed");
        return {};
    });
}

Result unpack_art(const ArtWork& work, const Paths& paths, const std::filesystem::path& archive, bool replace_own, const ProgressFn& progress, const std::atomic<bool>& cancel, const ArtPack& known) {
    if (!work) return detail::busy();
    return detail::guarded(paths, "art", progress, [&](auto& log) { return detail::unpack_impl(paths, archive, replace_own, progress, cancel, known, log); });
}

Result place_art(const ArtWork& work, const Paths& paths, bool replace_own) {
    if (!work) return detail::busy();
    return detail::guarded(paths, "art", {}, [&](auto& log) { return detail::place_impl(paths, replace_own, log); });
}

Result install_art(const ArtWork& work, const Paths& paths, const std::filesystem::path& archive, bool replace_own, const ProgressFn& progress, const std::atomic<bool>& cancel, const ArtPack& known) {
    if (art_in_use(paths)) return detail::game_running();
    Result r = unpack_art(work, paths, archive, replace_own, progress, cancel, known);
    if (!r) return r;
    r = place_art(work, paths, replace_own);
    std::error_code ec;
    if (!r) std::filesystem::remove_all(paths.data / detail::kWaiting, ec);     // such as a game that was started meanwhile
    return r;
}
} // namespace pc2::installer
