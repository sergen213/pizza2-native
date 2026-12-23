#include "formats/archive.h"
#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include <format>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include "core/paths.h"

namespace pc2::formats {
namespace {
constexpr std::string_view kMagic = "ResourceFile-ID-7654";
constexpr size_t kHeaderSize = 0x6c, kRecordSize = 20;
constexpr uint32_t kMaxVersion = 100;

char lower(char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; }

struct Mapping { std::shared_ptr<const void> owner; Bytes bytes; };

std::optional<Mapping> map_file(const std::filesystem::path& path, std::string& error) {
    const int fd = ::open(path.c_str(), O_RDONLY | O_CLOEXEC);
    struct stat st{};
    if (fd < 0 || fstat(fd, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size == 0) {
        error = std::format("{}: {}", path.string(), fd < 0 ? std::strerror(errno) : "not a readable file");
        if (fd >= 0) ::close(fd);
        return {};
    }
    const size_t size = size_t(st.st_size);
    void* base = mmap(nullptr, size, PROT_READ, MAP_PRIVATE, fd, 0);
    ::close(fd);
    if (base == MAP_FAILED) { error = std::format("{}: {}", path.string(), std::strerror(errno)); return {}; }
    return Mapping{{base, [size](const void* p) { munmap(const_cast<void*>(p), size); }}, {static_cast<const uint8_t*>(base), size}};
}

// Finds one named resource. Only the parts of the PE format needed for that are read.
std::optional<Bytes> find_pe_resource(Bytes file, std::string_view type, std::string_view name) {
    auto at = [&]<class T>(size_t offset, T& out) {
        if (offset > file.size() || file.size() - offset < sizeof(T)) return false;
        std::memcpy(&out, file.data() + offset, sizeof(T));
        return true;
    };
    uint32_t pe = 0, signature = 0, rsrc_rva = 0;
    uint16_t sections = 0, optional_size = 0;
    if (!at(0x3c, pe) || !at(pe, signature) || signature != 0x4550 || !at(pe + 6, sections) || !at(pe + 20, optional_size)
        || !at(size_t(pe) + 24 + 96 + 2 * 8, rsrc_rva)) return {};
    auto file_offset = [&](uint32_t rva) -> std::optional<size_t> {
        for (size_t i = 0, header = size_t(pe) + 24 + optional_size; i < sections; ++i, header += 40) {
            uint32_t base = 0, raw_size = 0, raw = 0;
            if (!at(header + 12, base) || !at(header + 16, raw_size) || !at(header + 20, raw)) return {};
            if (rva >= base && rva - base < raw_size) return size_t(raw) + (rva - base);
        }
        return {};
    };
    const auto root = file_offset(rsrc_rva);
    if (!root) return {};
    // Returns the offset field of the child with this name, or of the first child when name is empty.
    auto child = [&](size_t directory, std::string_view wanted) -> std::optional<uint32_t> {
        uint16_t named = 0, ids = 0;
        if (!at(directory + 12, named) || !at(directory + 14, ids)) return {};
        for (size_t i = 0; i < size_t(named) + ids; ++i) {
            uint32_t id = 0, target = 0;
            if (!at(directory + 16 + 8 * i, id) || !at(directory + 20 + 8 * i, target)) return {};
            if (wanted.empty()) return target;
            uint16_t length = 0;
            const size_t text = *root + (id & 0x7fffffff);
            if (!(id >> 31) || !at(text, length) || length != wanted.size()) continue;
            bool same = true;
            for (size_t c = 0; c < length && same; ++c) {
                uint16_t unit = 0;
                same = at(text + 2 + 2 * c, unit) && unit < 128 && lower(char(unit)) == lower(wanted[c]);
            }
            if (same) return target;
        }
        return {};
    };
    const auto by_type = child(*root, type);
    const auto by_name = by_type ? child(*root + (*by_type & 0x7fffffff), name) : std::nullopt;
    const auto leaf = by_name ? child(*root + (*by_name & 0x7fffffff), {}) : std::nullopt;
    uint32_t rva = 0, size = 0;
    if (!leaf || !at(*root + *leaf, rva) || !at(*root + *leaf + 4, size)) return {};
    const auto offset = file_offset(rva);
    if (!offset || *offset > file.size() || size > file.size() - *offset) return {};
    return file.subspan(*offset, size);
}
} // namespace

std::optional<Archive> Archive::parse(std::shared_ptr<const void> owner, Bytes bytes, std::string& error) {
    auto fail = [&](std::string_view what) { error = what; return std::nullopt; };
    if (bytes.size() < kHeaderSize || std::memcmp(bytes.data(), kMagic.data(), kMagic.size()) != 0) return fail("not a ResourceFile archive");
    Reader header(bytes.subspan(0x60, 12));
    const auto directory_size = header.read<uint32_t>(), version = header.read<uint32_t>(), scrambled = header.read<uint32_t>();
    if (version > kMaxVersion) return fail("archive version is newer than the game supports");
    if (!scrambled) return fail("archives with a plain directory are not supported by the game");
    if (directory_size < 4 || directory_size > bytes.size() - kHeaderSize) return fail("archive directory is truncated");

    std::vector<uint8_t> directory(directory_size);
    for (size_t i = 0; i < directory.size(); ++i) directory[i] = uint8_t((bytes[kHeaderSize + i] - uint8_t(i)) ^ 0xaa);
    Reader records(directory);
    const auto count = records.read<uint32_t>();
    if (count > (directory_size - 4) / kRecordSize) return fail("archive entry count exceeds the directory");
    const Bytes names = Bytes(directory).subspan(4 + size_t(count) * kRecordSize);

    Archive out;
    out.entries_.reserve(count);
    for (uint32_t i = 0; i < count; ++i) {
        Entry e;
        e.file_time = records.read<uint64_t>();
        e.size = records.read<uint32_t>();
        const auto offset = records.read<uint32_t>(), name_offset = records.read<uint32_t>();
        e.offset = kHeaderSize + uint64_t(offset);
        if (e.offset > bytes.size() || e.size > bytes.size() - e.offset) return fail(std::format("archive entry {} lies outside the file", i));
        if (name_offset >= names.size()) return fail(std::format("archive entry {} has a bad name offset", i));
        const Bytes field = names.subspan(name_offset);
        const std::string_view name = fixed_text(field);
        if (name.empty() || name.size() == field.size()) return fail(std::format("archive entry {} has no valid name", i));
        e.name = name;
        std::ranges::transform(e.name, e.name.begin(), lower);
        out.entries_.push_back(std::move(e));
    }
    std::ranges::stable_sort(out.entries_, {}, &Entry::name);
    std::string_view created = fixed_text(bytes.subspan(0x20, 0x40));
    if (created.starts_with("Created:")) created.remove_prefix(8);
    out.created_ = created;
    out.owner_ = std::move(owner);
    out.bytes_ = bytes;
    return out;
}

std::optional<Archive> Archive::open(const std::filesystem::path& path, std::string& error) {
    auto map = map_file(path, error);
    if (!map) return {};
    auto out = parse(std::move(map->owner), map->bytes, error);
    if (!out) error = std::format("{}: {}", path.string(), error);
    return out;
}

std::optional<Archive> Archive::from_bytes(std::vector<uint8_t> data, std::string& error) {
    auto owner = std::make_shared<const std::vector<uint8_t>>(std::move(data));
    const Bytes bytes = *owner;
    return parse(std::move(owner), bytes, error);
}

std::optional<Archive> Archive::open_embedded(const std::filesystem::path& executable, std::string& error) {
    auto map = map_file(executable, error);
    if (!map) return {};
    const auto resource = find_pe_resource(map->bytes, "ResourceFiles", "SpriteResource");
    if (!resource) { error = std::format("{}: no embedded SpriteResource", executable.string()); return {}; }
    auto out = parse(std::move(map->owner), *resource, error);
    if (!out) error = std::format("{}: {}", executable.string(), error);
    return out;
}

const Entry* Archive::find(std::string_view name) const {
    const auto it = std::ranges::lower_bound(entries_, name, {}, &Entry::name);
    return it != entries_.end() && it->name == name ? &*it : nullptr;
}

std::string canonical_name(Container container, std::string_view name) {
    struct Rule { Container container; std::string_view extension, directory; };
    static constexpr Rule rules[] = {
        {Container::Main, "spr", "sprites\\"}, {Container::Main, "ani", "sprites\\"}, {Container::Main, "fnt", "fonts\\"},
        {Container::Main, "tga", "pictures\\"}, {Container::Main, "pcx", "pictures\\"}, {Container::Main, "tab", "daten\\"},
        {Container::Main, "ini", "daten\\"}, {Container::Main, "bin", "daten\\"}, {Container::Main, "bik", "movies\\"},
        {Container::Main, "txt", "update\\"},
        {Container::Iso, "spr", "isodaten\\sprites\\"}, {Container::Iso, "ani", "isodaten\\anims\\"}, {Container::Iso, "pcx", "backgrounds\\"},
        {Container::Iso, "tga", "backgrounds\\"}, {Container::Iso, "iso", "isokarten\\"}, {Container::Iso, "db", "isodaten\\"},
        {Container::Iso, "idx", "isodaten\\"},
    };
    std::string out(name);
    std::ranges::transform(out, out.begin(), [](char c) { return c == '/' ? '\\' : lower(c); });
    if (container == Container::Sound) return "sound\\" + out;
    if (out.size() > 1 && out[1] == ':') return out;
    const size_t dot = out.rfind('.');
    if (dot == std::string::npos) return out;
    for (const Rule& r : rules)
        if (r.container == container && std::string_view(out).substr(dot + 1) == r.extension) return std::string(r.directory) + out;
    return out;
}

std::optional<GameArchives> GameArchives::open(const std::filesystem::path& game_dir, std::string& error) {
    // 0x404500 mounts update, main, movie, then the embedded archive; 0x5475a0 opens sound.pak in its own reader.
    static constexpr struct { std::string_view name; Container container; } order[] = {
        {"update", Container::Main}, {"main", Container::Main}, {"movie", Container::Main}, {"embedded", Container::Main},
        {"iso", Container::Iso}, {"sound", Container::Sound},
    };
    GameArchives out;
    for (const auto& [name, container] : order) {
        const bool embedded = name == "embedded";
        const std::string relative = embedded ? "fastfood2.exe" : std::format("Resources/{}.pak", name);
        const auto path = resolve_nocase(game_dir, relative);
        if (!path) { error = std::format("{} is missing from {}", relative, game_dir.string()); return {}; }
        auto archive = embedded ? Archive::open_embedded(*path, error) : Archive::open(*path, error);
        if (!archive) return {};
        out.archives_.push_back({std::string(name), container, std::move(*archive)});
    }
    return out;
}

std::optional<GameArchives::Found> GameArchives::find(Container container, std::string_view name) const {
    const std::string wanted = canonical_name(container, name);
    for (const Mounted& m : archives_)
        if (m.container == container)
            if (const Entry* e = m.archive.find(wanted)) return Found{&m, e, m.archive.data(*e)};
    return {};
}
} // namespace pc2::formats
