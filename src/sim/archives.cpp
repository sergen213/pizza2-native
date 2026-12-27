// The archives with the files of the game. A file on the disk comes before one in an archive.
#include "sim/archives.h"
#include <algorithm>
#include <cstring>
#include <span>
#include "sim/host.h"
#include "sim/original_sort.h"

namespace pc2::sim {
struct ArchiveHeader {
    static constexpr char kMagic[] = "ResourceFile-ID-7654\n\r";
    static constexpr int32_t kNewestVersion = 100;
    char magic[96];
    uint32_t index_bytes;
    int32_t version, is_scrambled;
    bool is_valid() const { return !std::memcmp(magic, kMagic, sizeof kMagic - 1) && version <= kNewestVersion; }
};
static_assert(sizeof(ArchiveHeader) == 0x6c);
namespace {
ArchivePorts* g_ports = nullptr;
void unscramble(std::span<uint8_t> bytes) {
    for (size_t i = 0; i < bytes.size(); ++i) bytes[i] = uint8_t(bytes[i] - i) ^ 0xaa;
}
// The original's C library changes A to Z only.
void to_small_letters(char* text) { for (; *text; ++text) if (*text >= 'A' && *text <= 'Z') *text += 'a' - 'A'; }
bool is_absolute(const char* path) { return path[0] && path[1] == ':'; }
} // namespace

void OpenFile::seek(int32_t by, From from) {
    switch (from) {
    case From::Begin: position = uint32_t(by); break;
    case From::Here: position += uint32_t(by); break;
    case From::End: position = bytes - uint32_t(by); break;
    }
    position = std::min(position, bytes);
}
void set_archive_ports(ArchivePorts& p) { g_ports = &p; }

void Archives::create() {
    lock.create();
    vtable = host().vtable(Class::Archives);
    std::strcpy(lock.name, "loadclass-crit");
    last_position = -1;
    last_file = 0;
    count = 0;
    files_first = 1;
    directory[0] = 0;
    for (OpenFile& f : open_files) f.used = 0;
    types = nullptr;
}
void Archives::destroy() {
    vtable = host().vtable(Class::Archives);
    while (count > 0) {
        const Archive& a = archives[--count];
        if (a.is_file) g_ports->close(a.file);
        host().release(a.index.get());
    }
    while (types) {
        FileType* const old = types.get();
        types = old->next;
        host().release(old);
    }
    lock.destroy();
}

// ---- archives ---------------------------------------------------------------------------------------------------------------
bool Archives::add_file(const char* path) {
    const Locked all(lock);
    if (count >= kArchives) return false;
    Archive& a = archives[count];
    last_file = 0;
    a.file = g_ports->open(path);
    std::strcpy(a.file_name, path);
    if (!a.file) return false;
    a.is_file = 1;
    ArchiveHeader h{};
    g_ports->read(&h, sizeof h, a.file);
    if (!h.is_valid()) {
        g_ports->close(a.file);
        return false;
    }
    a.index = static_cast<uint8_t*>(host().allocate(h.index_bytes));
    g_ports->read(a.index.get(), h.index_bytes, a.file);
    return read_index(a, h);
}
bool Archives::add_resource(const char* name) {
    const Locked all(lock);
    if (count >= kArchives) return false;
    Archive& a = archives[count];
    std::memset(a.file_name, 0, sizeof a.file_name);
    const uint8_t* const memory = g_ports->resource(name);
    if (!memory) return false;
    a.memory = memory;
    a.is_file = 0;
    a.file = 0;
    ArchiveHeader h;
    std::memcpy(&h, memory, sizeof h);
    if (!h.is_valid()) return false;
    a.index = static_cast<uint8_t*>(host().allocate(h.index_bytes));
    std::memcpy(a.index.get(), memory + sizeof h, h.index_bytes);
    return read_index(a, h);
}
bool Archives::read_index(Archive& a, const ArchiveHeader& h) {
    if (h.is_scrambled) unscramble({a.index.get(), h.index_bytes});
    a.count = reinterpret_cast<int32_t*>(a.index.get());
    a.entries = reinterpret_cast<ArchiveEntry*>(a.count.get() + 1);
    a.names = reinterpret_cast<const char*>(a.entries.get() + *a.count);
    const std::span entries(a.entries.get(), size_t(*a.count));
    for (ArchiveEntry& e : entries) e.name = a.names.get() + e.name.value;      // the file has their distance from the first one
    original_sort(entries, [](const ArchiveEntry& x, const ArchiveEntry& y) { return std::strcmp(x.name.get(), y.name.get()); });
    ++count;
    return true;
}
bool Archives::next(Cursor& c) {
    if (c.archive >= count) return false;
    if (++c.index >= *archives[c.archive].count) {
        c.index = 0;
        if (++c.archive >= count) return false;
    }
    const ArchiveEntry& e = archives[c.archive].entries[c.index];
    std::strcpy(c.name, e.name.get());
    std::memcpy(c.entry, &e, sizeof c.entry);
    return true;
}
bool Archives::find(const char* name, int32_t& archive, int32_t& entry) {
    for (archive = 0; archive < count; ++archive) {
        const std::span entries(archives[archive].entries.get(), size_t(*archives[archive].count));
        const auto e = std::ranges::lower_bound(entries, 0, {}, [&](const ArchiveEntry& x) { return std::strcmp(x.name.get(), name); });
        if (e == entries.end() || std::strcmp(e->name.get(), name)) continue;
        entry = int32_t(e - entries.begin());
        return true;
    }
    return false;
}

// ---- names --------------------------------------------------------------------------------------------------------------------
FileType* Archives::type(const char* extension) {
    std::string small = extension;
    to_small_letters(small.data());
    FileType* t = types.get();
    while (t && small != t->extension) t = t->next.get();
    return t;
}
void Archives::set_directory(const char* new_directory, const char* extension) {
    FileType* t = type(extension);
    if (t) std::strcpy(t->directory, new_directory);
    else {
        t = static_cast<FileType*>(host().allocate(sizeof(FileType)));
        std::strcpy(t->directory, new_directory);
        std::strcpy(t->extension, extension);
        to_small_letters(t->extension);
        t->next = types;
        types = t;
    }
    if (!std::string_view(t->directory).ends_with('\\')) std::strcat(t->directory, "\\");
}
void Archives::full_name(const char* name, char (&to)[kPathBytes]) {
    const char* const dot = is_absolute(name) ? nullptr : std::strrchr(name, '.');
    const FileType* const t = dot && std::strlen(dot) < sizeof t->directory ? type(dot + 1) : nullptr;
    std::strcpy(to, t ? t->directory : "");
    std::strcat(to, name);
    to_small_letters(to);
    std::ranges::replace(to, to + std::strlen(to), '/', '\\');
}
std::string Archives::path_of(const char* name) const { return is_absolute(name) ? name : std::string(directory) + name; }

// ---- files --------------------------------------------------------------------------------------------------------------------
OpenFile* Archives::open(const char* name) {
    const Locked all(lock);
    char full[kPathBytes];
    full_name(name, full);
    const auto free = std::ranges::find(open_files, 0, &OpenFile::used);
    if (free == std::end(open_files)) return nullptr;
    OpenFile& f = *free;
    f.used = 1;
    const auto open_alone = [&] {
        last_file = 0;
        const uint32_t file = g_ports->open(path_of(full).c_str());
        if (!file) return false;
        f.bytes = g_ports->size(file);
        f.offset = f.position = 0;
        f.archive = f.entry = kNone;
        f.file = file;
        f.kind = OpenFile::Alone;
        return true;
    };
    if (files_first && open_alone()) return &f;
    int32_t archive, entry;
    if (find(full, archive, entry)) {
        const Archive& a = archives[archive];
        f.bytes = a.entries[entry].bytes;
        f.offset = a.entries[entry].offset + uint32_t(sizeof(ArchiveHeader));
        f.archive = archive;
        f.entry = entry;
        f.position = 0;
        f.file = a.is_file ? a.file : 0;
        f.kind = a.is_file ? OpenFile::InArchive : OpenFile::InMemory;
        f.memory = a.is_file ? nullptr : a.memory;
        return &f;
    }
    if (!files_first && open_alone()) return &f;
    f.used = 0;
    return nullptr;
}
uint32_t Archives::open_handle(const char* name) {
    char full[kPathBytes];
    full_name(name, full);
    constexpr auto kFailed = uint32_t(kNone);
    if (files_first) if (const uint32_t h = g_ports->open_handle(path_of(full).c_str()); h != kFailed) return h;
    int32_t archive, entry;
    if (!find(full, archive, entry) || !archives[archive].is_file) return kFailed;
    const uint32_t h = g_ports->open_handle(archives[archive].file_name);
    if (h == kFailed) return h;
    if (g_ports->seek_handle(h, archives[archive].entries[entry].offset + uint32_t(sizeof(ArchiveHeader)))) return h;
    g_ports->close_handle(h);
    return kFailed;
}
uint32_t Archives::read(uint8_t* to, uint32_t bytes, OpenFile& f) {
    const Locked all(lock);
    if (f.position + bytes >= f.bytes) bytes = f.bytes - f.position;
    if (int32_t(bytes) < 0) return 0;
    const uint32_t from = f.offset + f.position;
    if (f.kind == OpenFile::InMemory) std::memcpy(to, f.memory.get() + from, bytes);
    else {
        if (last_file != f.file || last_position != int32_t(from)) g_ports->seek(f.file, from);
        bytes = g_ports->read(to, bytes, f.file);
        last_position = int32_t(from + bytes);
        last_file = f.file;
    }
    f.position += bytes;
    return bytes;
}
int32_t Archives::read_line(char* to, int32_t bytes, OpenFile& f) {
    const Locked all(lock);
    const int32_t most = bytes - 1;
    if (most < 1) {
        *to = 0;
        return 0;
    }
    if (f.position >= f.bytes) return kNone;
    int32_t n = 0;
    if (f.kind == OpenFile::InMemory) {
        while (n < most) {              // the original does not stop at the end of the file here: the texts end with a line end
            const char c = char(f.memory[ptrdiff_t(f.offset + f.position++)]);
            if (c == '\r') break;
            if (c != '\n') to[n++] = c;
        }
        to[n] = 0;
        return n;
    }
    if (last_file != f.file || last_position != int32_t(f.offset + f.position)) g_ports->seek(f.file, f.offset + f.position);
    while (n < most && f.position < f.bytes) {
        const int32_t c = g_ports->read_character(f.file);
        ++last_position;                // not set after a seek: then the next read moves there again, which does no harm
        ++f.position;
        if (c == '\r') break;
        if (c != '\n') to[n++] = char(c);
    }
    to[n] = 0;
    last_file = f.file;
    return n;
}
void Archives::close(OpenFile& f) {
    const Locked all(lock);
    if (f.kind == OpenFile::Alone) g_ports->close(f.file);
    f.used = 0;
}
} // namespace pc2::sim
