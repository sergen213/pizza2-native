// Whether a file with a saved game is whole, before anything is loaded from it.
#include "game/save_format.h"
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <fstream>
#include "sim/save_head.h"

namespace pc2::game {
bool check_save(const std::filesystem::path& file, std::string& why) {
    constexpr uint32_t kOldest = 0x29, kNewest = 0x2e, kEnd = 0x2a, kFixedPart = 0x6cc;
    // What follows the head: the ends of the eight parts, of which the last is written at the very end, and the version of the format.
    constexpr size_t kMagic = offsetof(sim::SaveHead, magic), kDirectory = sizeof(sim::SaveHead), kEntries = 8;
    constexpr size_t kEndOfFile = kDirectory + (kEntries - 1) * 4, kVersion = kDirectory + kEntries * 4;
    // Directory entries in the order the sections follow each other (writer 0x487b50); entry 7 is the end of the file.
    struct Section { int entry; const char* name; };
    constexpr Section order[] = {{1, "maps"}, {2, "characters"}, {0, "cities"}, {6, "persons"}, {4, "cars"}, {3, "players"}, {5, "companies"}, {7, "end"}};
    std::error_code ec;
    const uint64_t size = std::filesystem::file_size(file, ec);
    std::ifstream in(file, std::ios::binary);
    char head[kVersion + 4];
    if (ec || !in) { why = "the file cannot be read"; return false; }
    if (size < kFixedPart || !in.read(head, sizeof head)) { why = std::format("the file is only {} bytes long", size); return false; }
    const auto at = [&](size_t offset) { uint32_t v; std::memcpy(&v, head + offset, 4); return v; };
    if (at(kMagic) != sim::SaveHead::kMagic) { why = "it is not a Pizza Connection 2 save"; return false; }
    if (at(kEndOfFile) == 0) { why = "saving was interrupted"; return false; }
    if (at(kVersion) < kOldest || at(kVersion) > kNewest) { why = std::format("unknown format version {}", at(kVersion)); return false; }
    uint32_t last = kFixedPart;
    for (const auto& s : order) {
        const uint32_t end = at(kDirectory + size_t(s.entry) * 4);
        if (end < last || end > size) { why = std::format("section table damaged ({})", s.name); return false; }
        last = end;
    }
    if (last != size) { why = std::format("the file is {} bytes long instead of {}", size, last); return false; }
    uint32_t marker = 0;
    in.seekg(std::streamoff(size - 4));
    if (!in.read(reinterpret_cast<char*>(&marker), 4) || marker != kEnd) { why = "the end marker is missing"; return false; }
    return true;
}
} // namespace pc2::game
