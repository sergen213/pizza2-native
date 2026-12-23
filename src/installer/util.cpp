#include "installer/internal.h"
#include <cerrno>
#include <chrono>
#include <fcntl.h>
#include <format>
#include <memory>
#include <openssl/evp.h>
#include <stdexcept>
#include <sys/statvfs.h>
#include <unistd.h>

namespace pc2::installer::detail {
std::function<uint64_t(const fs::path&)> free_bytes_override;

std::string ascii_lower(std::string_view s) {
    std::string out(s);
    for (char& c : out)
        if (c >= 'A' && c <= 'Z') c = char(c + 32);
    return out;
}

bool valid_utf8(std::string_view s) {
    for (size_t i = 0; i < s.size();) {
        const auto c = uint8_t(s[i]);
        const int n = c < 0x80 ? 1 : c >= 0xC2 && c < 0xE0 ? 2 : c >= 0xE0 && c < 0xF0 ? 3 : c >= 0xF0 && c < 0xF5 ? 4 : 0;
        if (n == 0 || i + size_t(n) > s.size()) return false;
        for (int k = 1; k < n; ++k)
            if ((uint8_t(s[i + size_t(k)]) & 0xC0) != 0x80) return false;
        if (n > 2) {
            const auto d = uint8_t(s[i + 1]);
            if ((c == 0xE0 && d < 0xA0) || (c == 0xED && d >= 0xA0) || (c == 0xF0 && d < 0x90) || (c == 0xF4 && d >= 0x90)) return false;
        }
        i += size_t(n);
    }
    return true;
}

namespace {
template <class F> bool all_components(std::string_view p, F&& ok) {
    for (size_t i = 0; i <= p.size();) {
        const size_t e = std::min(p.find_first_of("/\\", i), p.size());
        if (!ok(p.substr(i, e - i))) return false;
        i = e + 1;
    }
    return true;
}
} // namespace

bool has_traversal(std::string_view p) {
    if (!p.empty() && (p[0] == '/' || p[0] == '\\')) return true;
    if (p.size() > 1 && p[1] == ':') return true;
    return !all_components(p, [](std::string_view c) { return c != ".."; });
}

bool is_safe_relative(std::string_view p) {
    if (p.empty() || p.size() > 1024 || has_traversal(p) || !valid_utf8(p)) return false;
    for (const char c : p)
        if (uint8_t(c) < 0x20 || c == 0x7F || c == '\\' || c == ':') return false;
    return all_components(p, [](std::string_view c) { return !c.empty() && c != "." && c.size() <= 255; });
}

namespace {
struct MdFree { void operator()(EVP_MD_CTX* c) const { EVP_MD_CTX_free(c); } };
using Md = std::unique_ptr<EVP_MD_CTX, MdFree>;
Md md_begin(const EVP_MD* algorithm) {
    Md ctx(EVP_MD_CTX_new());
    if (ctx && EVP_DigestInit_ex(ctx.get(), algorithm, nullptr) != 1) ctx.reset(); // MD5 under a FIPS policy
    return ctx;
}
std::string md_end(const Md& ctx) {
    unsigned char raw[EVP_MAX_MD_SIZE];
    unsigned n = 0;
    EVP_DigestFinal_ex(ctx.get(), raw, &n);
    std::string hex(size_t(n) * 2, '0');
    for (unsigned i = 0; i < n; ++i) {
        hex[i * 2] = "0123456789abcdef"[raw[i] >> 4];
        hex[i * 2 + 1] = "0123456789abcdef"[raw[i] & 15];
    }
    return hex;
}
} // namespace

std::string sha256_text(std::string_view s) {
    const Md ctx = md_begin(EVP_sha256());
    if (!ctx) throw std::runtime_error("SHA-256 is not available");
    EVP_DigestUpdate(ctx.get(), s.data(), s.size());
    return md_end(ctx);
}

std::optional<FileHash> hash_file(const fs::path& path, const std::atomic<bool>* cancel, const BytesFn& on_bytes, bool sync, Digest digest) {
    constexpr size_t kBlock = 1u << 20;
    const Md ctx = md_begin(digest == Digest::Md5 ? EVP_md5() : EVP_sha256());
    if (!ctx) { errno = ENOTSUP; return std::nullopt; }
    const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) return std::nullopt;
    ::posix_fadvise(fd, 0, 0, POSIX_FADV_SEQUENTIAL);
    const auto buffer = std::make_unique_for_overwrite<unsigned char[]>(kBlock);
    FileHash out;
    int error = 0;
    for (;;) {
        if (cancel && *cancel) { error = ECANCELED; break; }
        const ssize_t n = ::read(fd, buffer.get(), kBlock);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) error = errno;
        if (n <= 0) break;
        EVP_DigestUpdate(ctx.get(), buffer.get(), size_t(n));
        out.size += uint64_t(n);
        if (on_bytes) on_bytes(uint64_t(n));
    }
    if (!error && sync && ::fsync(fd) != 0) error = errno;
    ::close(fd);
    if (error) { errno = error; return std::nullopt; }
    out.digest = md_end(ctx);
    return out;
}

uint64_t free_bytes(const fs::path& path) {
    std::error_code ec;
    fs::path p = fs::absolute(path, ec);
    while (!fs::exists(p, ec) && p.has_relative_path()) p = p.parent_path();
    if (free_bytes_override) return free_bytes_override(p);
    struct statvfs st{};
    return ::statvfs(p.c_str(), &st) == 0 ? uint64_t(st.f_bavail) * st.f_frsize : 0;
}

std::string iso_time() {
    return std::format("{:%FT%TZ}", std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()));
}
} // namespace pc2::installer::detail
