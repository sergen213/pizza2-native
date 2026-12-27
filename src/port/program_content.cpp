// What of the program file the game needs: its texts and archives.
#include "port/program_content.h"
#include <cstring>
#include <utility>

namespace pc2::port {
namespace {
std::vector<std::string> g_texts;
guest::addr g_archive;                          // in game memory: open files point into it
std::vector<std::byte> g_furniture;
} // namespace

void set_program_content(std::vector<std::string> texts, const std::string& archive, const std::string& furniture) {
    g_texts = std::move(texts);
    g_archive = guest::alloc(archive.size(), false);
    std::memcpy(guest::ptr(g_archive), archive.data(), archive.size());
    const auto* const records = reinterpret_cast<const std::byte*>(furniture.data());
    g_furniture.assign(records, records + furniture.size());
}
const char* placeholder(size_t number) { return g_texts.at(number).c_str(); }
guest::addr& archive_in_program() { return g_archive; }
const std::byte* furniture_records() { return g_furniture.data(); }
} // namespace pc2::port
