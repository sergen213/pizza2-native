// Reading GOG's Inno Setup executable: what it is, whether it is complete, and which of its files are the game.
#include "installer/internal.h"
#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <format>
#include <map>
#include <unistd.h>
#include "core/log.h"

namespace pc2::installer {
namespace detail {
namespace {
template <class T> T load(std::string_view s, size_t at) { T v; std::memcpy(&v, s.data() + at, sizeof v); return v; } // x86 only

std::string read_head(const fs::path& p, size_t limit) {
    std::string out;
    const int fd = ::open(p.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) return out;
    out.resize(limit);
    size_t got = 0;
    for (ssize_t n; got < limit && (n = ::read(fd, out.data() + got, limit - got)) > 0;) got += size_t(n);
    ::close(fd);
    out.resize(got);
    return out;
}

// Inno Setup 5.1.5+ keeps this table in a resource of the setup stub: 12 bytes of magic, then u32 revision,
// total size, exe offset, exe size, exe CRC, header offset, data offset, table CRC.
// Data offset 0 means the files are in separate setup-N.bin slices.
struct SetupLoader { uint64_t total_size; bool external_slices; };
std::optional<SetupLoader> read_setup_loader(std::string_view head) {
    constexpr std::string_view kMagic("rDlPtS\xCD\xE6\xD7\x7B\x0B\x2A", 12);
    const size_t at = head.find(kMagic);
    if (at == head.npos || head.size() - at < 44 || load<uint32_t>(head, at + 12) != 1) return std::nullopt;
    return SetupLoader{load<uint32_t>(head, at + 16), load<uint32_t>(head, at + 36) == 0};
}

// ProductVersion from the version resource, e.g. "1.004 (1.006 DE) Hotfix.[51199057373375775]".
std::string read_product_version(std::string_view head) {
    std::string key;
    for (const char c : std::string_view("ProductVersion")) { key += c; key += '\0'; }
    size_t at = head.find(key);
    if (at == head.npos) return {};
    at += key.size();
    const auto unit = [&](size_t i) { return i + 2 <= head.size() ? load<uint16_t>(head, i) : uint16_t(0); };
    for (int pad = 0; pad < 4 && unit(at) == 0; ++pad) at += 2;
    std::string out;
    for (; out.size() < 128 && unit(at) != 0; at += 2) out += unit(at) >= 0x20 && unit(at) < 0x7F ? char(unit(at)) : '?';
    while (out.ends_with(' ')) out.pop_back();
    return out;
}

struct BinFile { fs::path path; std::string error; bool rar = false; };
BinFile read_bin(const fs::path& p) {
    BinFile b{p, {}, false};
    const std::string head = read_head(p, 12);
    std::error_code ec;
    const uint64_t size = fs::file_size(p, ec);
    b.rar = head.starts_with("Rar!");
    constexpr std::string_view kSlice("idska32\x1A", 8);
    if (head.starts_with(kSlice) && head.size() == 12 && !ec && size < load<uint32_t>(head, 8)) b.error = "is incomplete";
    else if (head.empty()) b.error = "is empty or cannot be read";
    return b;
}

// GOG names the parts <setup name>-1.bin, -2.bin, …
std::map<int, BinFile> find_bins(const fs::path& setup) {
    std::map<int, BinFile> out;
    const std::string prefix = ascii_lower(setup.stem().native()) + "-";
    std::error_code ec;
    for (fs::directory_iterator it(setup.parent_path(), ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = ascii_lower(it->path().filename().native());
        if (!name.starts_with(prefix) || !name.ends_with(".bin")) continue;
        const char* const a = name.data() + prefix.size();
        const char* const b = name.data() + name.size() - 4;
        int n = 0;
        if (const auto [p, e] = std::from_chars(a, b, n); a < b && e == std::errc{} && p == b && n >= 1 && n < 1000) out.emplace(n, read_bin(it->path()));
    }
    return out;
}

bool in_path(const char* program) {
    const char* path = std::getenv("PATH");
    for (std::string_view rest = path ? path : ""; !rest.empty();) {
        const size_t e = std::min(rest.find(':'), rest.size());
        if (e > 0 && ::access((fs::path(rest.substr(0, e)) / program).c_str(), X_OK) == 0) return true;
        rest.remove_prefix(std::min(e + 1, rest.size()));
    }
    return false;
}

std::string quoted(std::string_view line) {
    const size_t a = line.find('"'), b = line.rfind('"');
    return a == line.npos || b <= a ? std::string() : std::string(line.substr(a + 1, b - a - 1));
}

bool not_game_data(std::string_view lower) {
    // Directories innoextract creates for Inno Setup constants, GOG's redistributables and support files.
    static constexpr std::string_view kDirs[] = {"tmp", "app", "commonappdata", "userappdata", "localappdata", "win", "sys", "syswow64", "group", "__redist", "__support"};
    const size_t slash = lower.find('/');
    if (slash != lower.npos) return std::ranges::contains(kDirs, lower.substr(0, slash));
    return lower.starts_with("goggame-") || (lower.starts_with("galaxy_") && lower.ends_with(".exe")) || lower.starts_with("goglog") || lower == "gog.ico" || lower == "webcache.zip" || lower == "support.ico" || lower == kManifestName
        || (lower.starts_with("unins") && (lower.ends_with(".exe") || lower.ends_with(".dat") || lower.ends_with(".msg") || lower.ends_with(".ini")));
}
} // namespace

Layout plan_layout(const std::vector<FileEntry>& entries) {
    Layout out;
    std::map<std::string, const FileEntry*> by_name; // lower-case; the last of several language variants wins, as on disk
    for (const auto& e : entries) {
        if (has_traversal(e.path)) { out.error = std::format("the installer contains an unsafe file name: \"{}\"", e.path); return out; }
        by_name[ascii_lower(e.path)] = &e;
    }
    const std::string archive = ascii_lower(kMainArchive);
    size_t best = std::string::npos;
    for (const auto& [name, e] : by_name) {
        if (name != kExeName && !name.ends_with("/" + std::string(kExeName))) continue;
        const std::string root = name.substr(0, name.size() - kExeName.size());
        if (root.size() < best && by_name.contains(root + archive)) { best = root.size(); out.root = e->path.substr(0, best); }
    }
    if (best == std::string::npos) return out;
    const std::string root = ascii_lower(out.root);
    for (const auto& [name, e] : by_name) {
        if (!name.starts_with(root) || not_game_data(std::string_view(name).substr(best))) continue;
        FileEntry kept{e->path.substr(best), e->size, e->digest};
        if (!is_safe_relative(kept.path)) { out.error = std::format("the installer contains an unsafe file name: \"{}\"", kept.path); return out; }
        out.kept.push_back(std::move(kept));
    }
    std::ranges::sort(out.kept, {}, &FileEntry::path);
    out.found = true;
    return out;
}

Listing read_installer(const fs::path& setup) {
    Listing out;
    InstallerInfo& info = out.info;
    const auto fail = [&](Error code, std::string text) -> Listing& { info.code = code; info.error = std::move(text); return out; };
    std::error_code ec;
    info.path = fs::absolute(setup, ec);
    const auto status = fs::status(info.path, ec);
    if (!fs::exists(status)) return fail(Error::NotFound, std::format("\"{}\" does not exist.", setup.string()));
    if (!fs::is_regular_file(status)) return fail(Error::NotInno, std::format("\"{}\" is not a file.", setup.string()));
    info.file_size = fs::file_size(info.path, ec);

    const std::string head = read_head(info.path, 4u << 20);
    if (head.empty()) return fail(Error::Io, "The installer cannot be read. Check the file permissions.");
    const std::string product = read_product_version(head);
    const size_t bracket = product.find('[');
    info.setup_version = product.substr(0, bracket);
    while (info.setup_version.ends_with('.') || info.setup_version.ends_with(' ')) info.setup_version.pop_back();
    if (bracket != product.npos) info.build_id = product.substr(bracket + 1, product.find(']', bracket) - bracket - 1);

    const auto loader = read_setup_loader(head);
    if (loader && info.file_size < loader->total_size) {
        info.is_inno = true;
        return fail(Error::InvalidData, std::format("The installer is incomplete: {} of {} bytes are there. Download it again.", info.file_size, loader->total_size));
    }

    const auto tool = find_innoextract();
    if (!tool) return fail(Error::Io, "innoextract was not found. It ships with the AppImage; otherwise install your distribution's \"innoextract\" package.");
    std::string gog_id, first_error;
    bool in_languages = false;
    const auto header = run_child(*tool, {"--info", "--color=0", "--progress=0", info.path.string()}, [&](std::string_view line, bool is_stderr) {
        if (is_stderr) { if (first_error.empty()) first_error = line; return; }
        constexpr std::string_view kVersion = " - setup data version ", kGame = "GOG.com game ID is ";
        if (const size_t v = line.rfind(kVersion); line.starts_with("Inspecting ") && v != line.npos) {
            info.is_inno = true;
            info.title = quoted(line.substr(0, v));
            info.inno_version = line.substr(v + kVersion.size());
        } else if (line == "Languages:") in_languages = true;
        else if (in_languages && line.starts_with(" - ")) info.languages.emplace_back(line.substr(3, std::min(line.find(':'), line.size()) - 3));
        else {
            in_languages = false;
            if (line.starts_with(kGame)) gog_id = line.substr(kGame.size());
        }
    });
    if (!header.started) return fail(Error::Io, std::format("innoextract could not be started: {}", header.error));
    if (!info.is_inno || header.exit_code != 0) {
        // innoextract found an Inno Setup stub but cannot read what follows.
        if (loader || first_error.contains("setup data version") || first_error.contains("setup headers")) {
            info.is_inno = true;
            return fail(Error::NotInno, "This installer is damaged or was made with an Inno Setup version that innoextract does not support.");
        }
        return fail(Error::NotInno, "This is not a GOG offline installer (Inno Setup) for Windows.");
    }

    std::vector<FileEntry> files;
    const auto listing = run_child(*tool, {"--list", "--list-sizes", "--silent", "--color=0", "--progress=0", info.path.string()}, [&](std::string_view line, bool is_stderr) {
        FileEntry e;
        const auto [p, err] = std::from_chars(line.data(), line.data() + line.size(), e.size);
        if (is_stderr || err != std::errc{} || p == line.data() + line.size() || *p != ' ') return;
        e.path = std::string(p + 1, line.data() + line.size());
        files.push_back(std::move(e));
    });
    if (listing.exit_code != 0) return fail(Error::InvalidData, "The file list of the installer cannot be read; the file is probably damaged.");

    bool rar = false;
    std::string bad_bin;
    const auto bins = find_bins(info.path);
    const auto bin_name = [&](int n) { return info.path.parent_path() / std::format("{}-{}.bin", info.path.stem().string(), n); };
    for (int n = 1; n < (bins.empty() ? 1 : bins.rbegin()->first); ++n)
        if (!bins.contains(n)) info.missing_bin_files.push_back(bin_name(n));
    if (bins.empty() && loader && loader->external_slices) info.missing_bin_files.push_back(bin_name(1));
    for (const auto& [n, b] : bins) {
        info.bin_files.push_back(b.path);
        rar = rar || b.rar;
        if (!b.error.empty() && bad_bin.empty()) bad_bin = std::format("\"{}\" {}. Download it again.", b.path.filename().string(), b.error);
    }

    out.layout = plan_layout(files);
    const std::string title = ascii_lower(info.title);
    // With RAR parts the setup file does not list the game's files, so only its identity is known.
    info.is_pizza2 = out.layout.found || ((rar || !info.missing_bin_files.empty()) && (gog_id == kGogGameId || title.starts_with("pizza connection 2") || title.starts_with("fast food tycoon 2")));
    uint64_t bytes = 0;
    for (const auto& f : out.layout.kept) bytes += f.size;
    if (!out.layout.found)
        for (const auto& p : info.bin_files) bytes += fs::file_size(p, ec) * 2;
    info.required_bytes = bytes + kHeadroom;

    if (!out.layout.error.empty()) return fail(Error::InvalidData, "Refusing this installer: " + out.layout.error + ".");
    if (!info.is_pizza2) return fail(Error::NotPizza2, std::format("This installer contains \"{}\", not Pizza Connection 2.", info.title));
    if (!info.missing_bin_files.empty()) {
        std::string names;
        for (const auto& p : info.missing_bin_files) names += (names.empty() ? "\"" : ", \"") + p.filename().string() + "\"";
        return fail(Error::MissingBin, std::format("The installer has more parts. Put {} next to it and try again.", names));
    }
    if (!bad_bin.empty()) return fail(Error::InvalidData, bad_bin);
    if (rar && !in_path("unrar") && !in_path("unar") && !in_path("rar")) return fail(Error::Io, "The .bin parts of this installer are RAR archives. Install \"unrar\" or \"unar\" and try again.");
    return out;
}
} // namespace detail

std::optional<std::filesystem::path> find_innoextract() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const fs::path here = fs::read_symlink("/proc/self/exe", ec).parent_path();
    std::vector<fs::path> candidates;
    if (!ec) candidates = {here / "innoextract", here / "../libexec/pizza2-native/innoextract", here / "../lib/pizza2-native/innoextract"};
    const char* path = std::getenv("PATH");
    for (std::string_view rest = path ? path : ""; !rest.empty();) {
        const size_t e = std::min(rest.find(':'), rest.size());
        if (e > 0) candidates.push_back(fs::path(rest.substr(0, e)) / "innoextract");
        rest.remove_prefix(std::min(e + 1, rest.size()));
    }
    for (const auto& c : candidates)
        if (fs::is_regular_file(c, ec) && ::access(c.c_str(), X_OK) == 0) return c.lexically_normal();
    return std::nullopt;
}

InstallerInfo inspect(const std::filesystem::path& setup_exe) {
    try {
        return detail::read_installer(setup_exe).info;
    } catch (const std::exception& e) {
        InstallerInfo info;
        info.path = setup_exe;
        info.code = Error::Io;
        info.error = std::format("The installer cannot be read: {}", e.what());
        return info;
    }
}
} // namespace pc2::installer
