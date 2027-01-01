// What the game has in its program instead of a file: see ProgramContent in installer.h.
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include "core/atomic_file.h"
#include "core/log.h"
#include "installer/staging.h"

namespace pc2::installer {
namespace {
// Where the texts are in the one executable that every release has. The game's authors put them into the layouts of the windows; the order is
// the one of sim::placeholder().
constexpr uint32_t kPlaces[] = {
    0x163e7c, 0x164150, 0x1640e4, 0x1640d8, 0x1641c4, 0x1641a8, 0x164294, 0x164284, 0x164468, 0x164460, 0x164454, 0x16452c, 0x1644d4, 0x164640,
    0x164624, 0x1646b0, 0x164698, 0x16479c, 0x164900, 0x164a04, 0x1649f4, 0x1649ec, 0x1649e4, 0x164ad8, 0x164ac4, 0x164ab8, 0x164be4, 0x164bdc,
    0x164d38, 0x164d60, 0x16507c, 0x165068, 0x165034, 0x16510c, 0x165138, 0x165244, 0x1651c4, 0x165290, 0x1654e4, 0x1655bc, 0x1655a4, 0x165574,
    0x16554c, 0x165534, 0x165798, 0x165890, 0x165880, 0x165870, 0x165a98, 0x165a88, 0x165a7c, 0x165cec, 0x165cd0, 0x165cb4, 0x165c98, 0x165c8c,
    0x165c7c, 0x165c68, 0x165c58, 0x165c48, 0x165c34, 0x165c24, 0x165c0c, 0x165bf4, 0x165bdc, 0x165bc4, 0x165bac, 0x165b94, 0x165b84, 0x165b64,
    0x165e34, 0x165e28, 0x165e20, 0x165e18, 0x165e04, 0x165df8, 0x165df0, 0x165de4, 0x165dd0, 0x165dc8, 0x165dbc, 0x165db4, 0x165dac, 0x165da4,
    0x165e84, 0x1660d4, 0x1660cc, 0x1660c4, 0x1660b8, 0x1660b0, 0x1660a4, 0x16609c, 0x166090, 0x166084, 0x166070, 0x166060, 0x166054, 0x16604c,
    0x166040, 0x166030, 0x1660f4, 0x1661f0, 0x1661d0, 0x1661c4, 0x1661b8, 0x166258, 0x166238, 0x16636c, 0x166364, 0x16635c, 0x166340, 0x1663fc,
    0x16644c, 0x16643c, 0x166428, 0x1664b8, 0x16650c, 0x1664fc, 0x166538, 0x1665e0, 0x1665c8, 0x16661c, 0x166600, 0x166640, 0x1666ac, 0x1666d8,
    0x166728, 0x16670c, 0x16674c, 0x166814, 0x1667f0, 0x166844, 0x166880, 0x166868, 0x1668f8, 0x166958, 0x166940, 0x1669a4, 0x166a10, 0x166a00,
    0x1669f0, 0x166aa4, 0x166a90, 0x166a78, 0x166a64, 0x166a5c, 0x166a48, 0x166a34, 0x166b1c, 0x166af0, 0x166b74, 0x166b44, 0x166bf8, 0x166d10,
    0x166d08, 0x166cfc, 0x166cf0, 0x166ce0, 0x166cd8, 0x166ccc, 0x166cbc, 0x166cac, 0x166ca4, 0x166c98, 0x166d70, 0x166da8, 0x166d94, 0x166e24,
    0x166df8, 0x166e48, 0x166ea8, 0x166ea0, 0x166e88, 0x166fe4, 0x166f64, 0x166ef8, 0x166edc, 0x167104, 0x16712c, 0x167220, 0x167178, 0x1672b8,
    0x167364, 0x167358, 0x167350, 0x167344, 0x167334, 0x167328, 0x16731c, 0x1673e8, 0x1673d8, 0x1673c8, 0x16744c, 0x167544, 0x164768, 0x167470,
};
static_assert(std::size(kPlaces) == kProgramTexts);
constexpr uint32_t kArchivePlace = 0x178940, kFurniturePlace = 0x16d160;
constexpr std::string_view kArchiveBeginning = "ResourceFile-ID-7654";
constexpr int32_t kEndOfFurniture = 12;             // in place of the kind of a piece

bool is_complete(const ProgramContent& c) {
    int32_t end = 0;
    if (c.furniture.size() == kProgramFurnitureBytes) std::memcpy(&end, &c.furniture[kProgramFurnitureBytes - sizeof end], sizeof end);
    return c.texts.size() == kProgramTexts && c.archive.size() == kProgramArchiveBytes && c.archive.starts_with(kArchiveBeginning) && end == kEndOfFurniture;
}

std::string content_of(const std::filesystem::path& file) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(file, ec)) return {};
    std::ifstream in(file, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}
ProgramContent from_program(const std::filesystem::path& exe) {
    const std::string program = content_of(exe);
    ProgramContent c;
    if (program.size() < kArchivePlace + kProgramArchiveBytes) return c;
    for (const uint32_t place : kPlaces) c.texts.emplace_back(program.c_str() + place);
    c.archive = program.substr(kArchivePlace, kProgramArchiveBytes);
    c.furniture = program.substr(kFurniturePlace, kProgramFurnitureBytes);
    return c;
}

// Our file: a mark, the sizes of the three parts, the parts. The texts have a zero at their ends.
constexpr std::string_view kMark = "PC2-content-1\n";
std::string to_file(const ProgramContent& c) {
    std::string texts;
    for (const std::string& t : c.texts) texts.append(t.c_str(), t.size() + 1);
    std::string file(kMark);
    for (const std::string_view part : {std::string_view(texts), std::string_view(c.archive), std::string_view(c.furniture)}) {
        const auto bytes = uint32_t(part.size());
        file.append(reinterpret_cast<const char*>(&bytes), sizeof bytes);
    }
    return file + texts + c.archive + c.furniture;
}
ProgramContent from_file(const std::string& file) {
    uint32_t bytes[3];
    constexpr size_t kParts = kMark.size() + sizeof bytes;
    if (file.size() < kParts || !file.starts_with(kMark)) return {};
    std::memcpy(bytes, &file[kMark.size()], sizeof bytes);
    if (uint64_t(bytes[0]) + bytes[1] + bytes[2] != file.size() - kParts) return {};
    ProgramContent c;
    const size_t end_of_texts = kParts + bytes[0];
    for (size_t at = kParts, end; at < end_of_texts && (end = file.find('\0', at)) < end_of_texts; at = end + 1) c.texts.push_back(file.substr(at, end - at));
    c.archive = file.substr(end_of_texts, bytes[1]);
    c.furniture = file.substr(end_of_texts + bytes[1], bytes[2]);
    return c;
}
bool keep(const Paths& paths, const ProgramContent& c) {
    if (!write_file_atomic(paths.program_content(), to_file(c))) return false;
    std::error_code ignored;
    std::filesystem::remove(paths.data / "program-texts.ldf", ignored);     // earlier versions kept only the texts
    return true;
}
} // namespace

namespace detail {
std::optional<ProgramContent> cached_program_content(const Paths& paths) {
    ProgramContent c = from_file(content_of(paths.program_content()));
    if (!is_complete(c)) return std::nullopt;
    return c;
}

MaybeFailure restore_program_content(const Paths& paths, const fs::path& exe) {
    const ProgramContent c = from_program(exe);
    if (!is_complete(c)) return Failure{Error::InvalidData, "The installer does not contain usable program data."};
    if (!keep(paths, c)) return Failure{Error::Io, "Could not write " + paths.program_content().string()};
    return std::nullopt;
}
} // namespace detail

std::optional<ProgramContent> program_content(const Paths& paths, const std::filesystem::path& game_dir) {
    if (auto cached = detail::cached_program_content(paths)) return cached;
    const auto exe = resolve_nocase(game_dir, detail::kExeName);
    if (!exe) return std::nullopt;
    ProgramContent c = from_program(*exe);
    if (!is_complete(c)) return std::nullopt;
    if (!keep(paths, c)) log::warn(log::Cat::Installer, "cannot write {}", paths.program_content().string());
    return c;
}
} // namespace pc2::installer
