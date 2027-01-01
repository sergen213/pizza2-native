#include "launcher/saves.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <format>
#include <fstream>
#include <strings.h>
#include "core/save_name.h"

// Backup and restore follow bugs-bunny-time-linux apps/launcher/files.cpp (commit 41f2348).
namespace fs = std::filesystem;
namespace pc2::launcher {
namespace {
constexpr uint32_t kMagic = 0x13738317;         // at 0xEC
constexpr size_t kHeaderBytes = 0x114;          // header, first state block and data version
constexpr uint32_t kLastRefusedData = 0x28;
constexpr std::string_view kFolders[] = {"games", "piz", "menu"};

bool iequals(std::string_view a, std::string_view b) { return a.size() == b.size() && strncasecmp(a.data(), b.data(), a.size()) == 0; }
bool has_extension(const fs::path& p, std::string_view ext) { return iequals(p.extension().native(), ext); }

std::string from_cp1252(const char* text, size_t max) {
    static constexpr char16_t kHigh[32] = {0x20AC, 0x81, 0x201A, 0x192, 0x201E, 0x2026, 0x2020, 0x2021, 0x2C6, 0x2030, 0x160, 0x2039, 0x152, 0x8D, 0x17D, 0x8F,
                                           0x90, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x2DC, 0x2122, 0x161, 0x203A, 0x153, 0x9D, 0x17E, 0x178};
    std::string out;
    for (size_t i = 0; i < max && text[i]; ++i) {
        const auto byte = uint8_t(text[i]);
        const char16_t c = byte >= 0x80 && byte < 0xA0 ? kHigh[byte - 0x80] : byte;
        if (c < 0x20) continue;
        if (c < 0x80) out += char(c);
        else if (c < 0x800) { out += char(0xC0 | c >> 6); out += char(0x80 | (c & 63)); }
        else { out += char(0xE0 | c >> 12); out += char(0x80 | (c >> 6 & 63)); out += char(0x80 | (c & 63)); }
    }
    return out;
}

template <class T> T at(const char* bytes, size_t offset) {
    T value;
    std::memcpy(&value, bytes + offset, sizeof value);
    return value;
}

// The entry of dir with this name in any letter case, or an empty path.
fs::path child(const fs::path& dir, std::string_view name) {
    if (dir.empty()) return {};
    std::error_code ec;
    if (fs::path exact = dir / name; fs::exists(exact, ec)) return exact;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
        if (iequals(it->path().filename().native(), name)) return it->path();
    return {};
}

std::vector<fs::path> files_in(const fs::path& dir) {
    std::vector<fs::path> out;
    std::error_code ec;
    if (dir.empty()) return out;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
        if (std::error_code type; it->is_regular_file(type)) out.push_back(it->path());
    std::ranges::sort(out);
    return out;
}

bool is_autosave(const fs::path& p) { return strncasecmp(p.filename().c_str(), "auto_", 5) == 0; }

bool same_content(const fs::path& a, const fs::path& b) {
    std::error_code ec;
    if (fs::file_size(a, ec) != fs::file_size(b, ec) || ec) return false;
    std::ifstream x(a, std::ios::binary), y(b, std::ios::binary);
    std::array<char, 65536> p, q;
    while (x && y) {
        x.read(p.data(), p.size());
        y.read(q.data(), q.size());
        if (x.gcount() != y.gcount() || std::memcmp(p.data(), q.data(), size_t(x.gcount())) != 0) return false;
    }
    return x.eof() && y.eof();
}

// A new file appears complete or not at all.
std::error_code copy_new(const fs::path& from, const fs::path& to) {
    std::error_code ec, ignored;
    const fs::path partial = to.native() + ".partial";
    fs::copy_file(from, partial, fs::copy_options::overwrite_existing, ec);
    if (!ec) {
        fs::permissions(partial, fs::perms::owner_read | fs::perms::owner_write, fs::perm_options::add, ignored);
        if (const auto time = fs::last_write_time(from, ignored); !ignored) fs::last_write_time(partial, time, ignored);
        fs::rename(partial, to, ec);
    }
    if (ec) fs::remove(partial, ignored);
    return ec;
}

// hidden: the same folder below the game directory. Its file of this name would disappear behind the new one,
// which only does no harm when both are the same.
fs::path free_name(const fs::path& dir, const fs::path& hidden, const fs::path& source, SaveKind kind) {
    const auto taken = [&](const std::string& name) { return !child(dir, name).empty() || !child(hidden, name).empty(); };
    const bool game = kind == SaveKind::Game || kind == SaveKind::Autosave;
    if (const auto file = source.filename(); (!game || save_slot(file.native(), kind == SaveKind::Autosave) >= 0) && child(dir, file.native()).empty())
        if (const auto other = child(hidden, file.native()); other.empty() || same_content(other, source)) return dir / file;
    if (game) {
        // The game takes the first missing number as its next slot (0x4a13e0), so filling it keeps the row unbroken.
        for (int n = 0;; ++n)
            if (const auto name = std::format("save_{:03}.piz", n); !taken(name)) return dir / name;
    }
    for (int n = 2;; ++n)
        if (const auto name = std::format("{}_{}{}", source.stem().native(), n, source.extension().native()); !taken(name)) return dir / name;
}

struct Source { fs::path file; SaveKind kind; };

std::vector<Source> find_source_saves(const fs::path& root) {
    std::vector<Source> out;
    const auto add_games = [&](const fs::path& dir) {
        for (const auto& f : files_in(dir))
            if (has_extension(f, ".piz")) out.push_back({f, is_autosave(f) ? SaveKind::Autosave : SaveKind::Game});
    };
    const auto add_all = [&](const fs::path& dir, std::string_view ext, SaveKind kind) {
        for (const auto& f : files_in(dir))
            if (has_extension(f, ext)) out.push_back({f, kind});
    };
    fs::path base = child(root, "save");
    if (base.empty()) base = root;
    add_games(child(base, "games"));
    add_all(child(base, "piz"), ".piz", SaveKind::Recipe);
    add_all(child(base, "menu"), ".men", SaveKind::Menu);
    if (!out.empty()) return out;
    const std::string name = root.filename().native();
    if (iequals(name, "piz")) add_all(root, ".piz", SaveKind::Recipe);
    else if (iequals(name, "menu")) add_all(root, ".men", SaveKind::Menu);
    else add_games(root);
    return out;
}

SaveResult failed(SaveError error, std::string detail) {
    SaveResult r;
    r.error = error;
    r.detail = std::move(detail);
    return r;
}

std::error_code copy_folders(const fs::path& from, const fs::path& to, bool& any) {
    std::error_code ec;
    fs::create_directories(to, ec);
    for (const auto folder : kFolders) {
        const auto source = child(from, folder);
        if (ec || source.empty()) continue;
        any = any || !files_in(source).empty();
        fs::copy(source, to / folder, fs::copy_options::recursive, ec);
    }
    return ec;
}
} // namespace

std::optional<SaveHeader> read_save_header(const fs::path& file) {
    std::array<char, kHeaderBytes> h{};
    std::ifstream in(file, std::ios::binary);
    in.read(h.data(), h.size());
    if (in.gcount() < 0xF0 || at<uint32_t>(h.data(), 0xEC) != kMagic) return std::nullopt;
    SaveHeader out;
    out.title = from_cp1252(h.data(), 0x40);
    out.player = from_cp1252(h.data() + 0x40, 0x40);
    out.second_name = from_cp1252(h.data() + 0x80, 0x40);
    out.players = uint8_t(h[0xC0]);
    out.hour = at<int32_t>(h.data(), 0xC8);
    out.minute = at<int32_t>(h.data(), 0xCC);
    out.month = at<int32_t>(h.data(), 0xD0) + 1;
    out.year = at<int32_t>(h.data(), 0xD4);
    const auto word = [&](size_t i) { return int(at<uint16_t>(h.data(), 0xD8 + i * 2)); }; // SYSTEMTIME; word 2 is the weekday
    out.saved = {word(0), word(1), word(3), word(4), word(5), word(6)};
    out.data_version = at<uint32_t>(h.data(), 0x110);
    out.loadable = size_t(in.gcount()) == h.size() && at<uint32_t>(h.data(), 0x10C) != 0 && out.data_version > kLastRefusedData && out.data_version < 0x10000;
    return out;
}

std::vector<SaveFile> list_saves(const fs::path& save_dir, const fs::path& game_save_dir) {
    std::vector<SaveFile> out;
    const auto add_from = [&](const fs::path& root, std::string_view folder, std::string_view ext, SaveKind kind) {
        for (const auto& f : files_in(child(root, folder))) {
            if (!has_extension(f, ext)) continue;
            const bool second = &root == &game_save_dir;
            if (second && !child(child(save_dir, folder), f.filename().native()).empty()) continue;
            std::error_code ec;
            SaveFile s{.path = f, .kind = kind, .size = fs::file_size(f, ec), .modified = fs::last_write_time(f, ec), .in_game_folder = second, .header = {}};
            if (kind == SaveKind::Game) {
                if (is_autosave(f)) s.kind = SaveKind::Autosave;
                s.header = read_save_header(f);
            }
            out.push_back(std::move(s));
        }
    };
    const auto add = [&](std::string_view folder, std::string_view ext, SaveKind kind) {
        add_from(save_dir, folder, ext, kind);
        if (!game_save_dir.empty()) add_from(game_save_dir, folder, ext, kind);
    };
    add("games", ".piz", SaveKind::Game);
    std::ranges::stable_sort(out, [](const SaveFile& a, const SaveFile& b) {
        return (a.header ? a.header->saved : std::array<int, 6>{}) > (b.header ? b.header->saved : std::array<int, 6>{});
    });
    add("piz", ".piz", SaveKind::Recipe);
    add("menu", ".men", SaveKind::Menu);
    return out;
}

SaveResult import_saves(const fs::path& source, const fs::path& save_dir, const fs::path& game_save_dir) {
    std::error_code ec;
    const auto real_source = fs::weakly_canonical(source, ec), real_target = fs::weakly_canonical(save_dir, ec);
    if (const auto relative = real_source.lexically_relative(real_target); (!relative.empty() && *relative.begin() != "..") || fs::equivalent(child(source, "save"), save_dir, ec))
        return failed(SaveError::SameFolder, source.native());
    const auto found = find_source_saves(source);
    if (found.empty()) return failed(SaveError::NothingFound, source.native());
    SaveResult result;
    for (const auto& [file, kind] : found) {
        const bool game = kind == SaveKind::Game || kind == SaveKind::Autosave;
        const auto header = game ? read_save_header(file) : std::nullopt;
        if (game ? !(header && header->loadable) : fs::file_size(file, ec) == 0) { result.rejected.push_back(file); continue; }
        const auto folder_name = kFolders[game ? 0 : kind == SaveKind::Recipe ? 1 : 2];
        fs::path folder = child(save_dir, folder_name);
        if (folder.empty()) folder = save_dir / folder_name;
        fs::create_directories(folder, ec);
        if (ec) { result.error = SaveError::Io; result.detail = folder.native() + ": " + ec.message(); return result; }
        if (std::ranges::any_of(files_in(folder), [&](const fs::path& existing) { return same_content(existing, file); })) { ++result.duplicates; continue; }
        const auto target = free_name(folder, game_save_dir.empty() ? fs::path() : child(game_save_dir, folder_name), file, kind);
        if (const auto error = copy_new(file, target)) { result.error = SaveError::Io; result.detail = file.native() + ": " + error.message(); return result; }
        result.imported.push_back(target);
    }
    return result;
}

SaveResult backup_saves(const fs::path& save_dir, const fs::path& backup_root, std::string_view suffix) {
    const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
    const auto stamp = std::format("{:%Y%m%d-%H%M%S}{}", std::chrono::current_zone()->to_local(now), suffix);
    std::error_code ec;
    fs::path target = backup_root / stamp;
    for (int n = 2; fs::exists(target, ec); ++n) target = backup_root / std::format("{}-{}", stamp, n);
    const fs::path partial = target.native() + ".partial";
    bool any = false;
    ec = copy_folders(save_dir, partial, any);
    if (!ec && any) fs::rename(partial, target, ec);
    std::error_code ignored;
    if (ec || !any) fs::remove_all(partial, ignored);
    if (ec) return failed(SaveError::Io, target.native() + ": " + ec.message());
    if (!any) return failed(SaveError::Empty, save_dir.native());
    SaveResult result;
    result.path = target;
    return result;
}

SaveResult restore_saves(const fs::path& backup, const fs::path& save_dir, const fs::path& backup_root) {
    if (std::ranges::all_of(kFolders, [&](auto folder) { return child(backup, folder).empty(); })) return failed(SaveError::NotABackup, backup.native());
    auto result = backup_saves(save_dir, backup_root, "-before-restore");
    if (!result && result.error != SaveError::Empty) return result;
    result.error = SaveError::None;
    result.detail.clear();

    const fs::path fresh = save_dir / ".restore-new", old = save_dir / ".restore-old";
    std::error_code ec, ignored;
    fs::remove_all(fresh, ignored);
    fs::remove_all(old, ignored);
    bool any = false;
    ec = copy_folders(backup, fresh, any);
    if (!ec) fs::create_directories(old, ec);
    std::vector<std::pair<fs::path, fs::path>> moved; // from, to; undone in reverse when a step fails
    const auto move = [&](const fs::path& from, const fs::path& to) {
        if (ec) return;
        fs::rename(from, to, ec);
        if (!ec) moved.emplace_back(from, to);
    };
    for (const auto folder : kFolders) {
        if (const auto current = child(save_dir, folder); !current.empty()) move(current, old / folder);
        if (fs::exists(fresh / folder, ignored)) move(fresh / folder, save_dir / folder);
    }
    if (ec) {
        for (auto it = moved.rbegin(); it != moved.rend(); ++it) fs::rename(it->second, it->first, ignored);
        result.error = SaveError::Io;
        result.detail = save_dir.native() + ": " + ec.message();
    }
    fs::remove_all(fresh, ignored);
    if (fs::is_empty(old, ignored) || !ec) fs::remove_all(old, ignored);
    return result;
}

std::vector<fs::path> list_backups(const fs::path& backup_root) {
    std::vector<fs::path> out;
    std::error_code ec;
    for (fs::directory_iterator it(backup_root, ec), end; !ec && it != end; it.increment(ec))
        if (it->is_directory(ec) && it->path().extension() != ".partial") out.push_back(it->path());
    std::ranges::sort(out, std::greater{});
    return out;
}
} // namespace pc2::launcher
