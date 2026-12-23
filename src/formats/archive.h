#pragma once
// "ResourceFile-ID-7654" containers (*.pak and the one embedded in the executable). See docs/resource-formats.md.
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include "formats/reader.h"

namespace pc2::formats {
struct Entry {
    std::string name;      // lower case with '\\' separators, as the game looks it up
    uint64_t offset = 0;   // absolute, from the start of the container
    uint32_t size = 0;
    uint64_t file_time = 0; // Windows FILETIME of the packed file
};

// Read-only and cheap to copy: the bytes are shared and entry data points into them.
class Archive {
public:
    static std::optional<Archive> open(const std::filesystem::path&, std::string& error); // memory-mapped
    static std::optional<Archive> from_bytes(std::vector<uint8_t>, std::string& error);
    // The PE resource "SpriteResource" of type "ResourceFiles" inside the game executable.
    static std::optional<Archive> open_embedded(const std::filesystem::path& executable, std::string& error);

    const std::vector<Entry>& entries() const { return entries_; } // sorted by name
    const Entry* find(std::string_view name) const;                // exact, already canonical name
    Bytes data(const Entry& e) const { return bytes_.subspan(e.offset, e.size); }
    const std::string& created() const { return created_; }

private:
    static std::optional<Archive> parse(std::shared_ptr<const void> owner, Bytes, std::string& error);
    std::shared_ptr<const void> owner_;
    Bytes bytes_;
    std::vector<Entry> entries_;
    std::string created_;
};

// The game keeps separate containers per subsystem; each has its own default directory for every file extension.
enum class Container { Main, Iso, Sound };

// "UHR.spr" -> "sprites\\uhr.spr". Mirrors 0x402b80: the directory registered for the extension is prepended even
// when the name already has one.
std::string canonical_name(Container, std::string_view name);

// All archives of an installation in the game's search order; the first archive holding a name wins.
class GameArchives {
public:
    struct Mounted { std::string name; Container container; Archive archive; };
    struct Found { const Mounted* source; const Entry* entry; Bytes data; };

    static std::optional<GameArchives> open(const std::filesystem::path& game_dir, std::string& error);
    const std::vector<Mounted>& archives() const { return archives_; }
    std::optional<Found> find(Container, std::string_view name) const; // name as the game code spells it

private:
    std::vector<Mounted> archives_;
};
} // namespace pc2::formats
