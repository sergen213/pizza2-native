#pragma once
// Art packs in the form of the release, made in memory.
#include <cstdint>
#include <format>
#include <map>
#include <string>

namespace pc2::installer::test {
inline void seal(std::string& archive, size_t header) {
    archive.replace(header + 148, 8, 8, ' ');
    unsigned sum = 0;
    for (size_t i = 0; i < 512; ++i) sum += uint8_t(archive[header + i]);
    archive.replace(header + 148, 8, std::format("{:06o}", sum) + std::string("\0 ", 2));
}
inline std::string member(const std::string& name, const std::string& content, char type = '0', const std::string& prefix = "") {
    std::string h(512, '\0');
    const auto set = [&](size_t at, const std::string& s) { h.replace(at, s.size(), s); };
    set(0, name);
    set(100, "0000644"); set(108, "0000000"); set(116, "0000000");
    set(124, std::format("{:011o}", content.size()));
    set(136, "00000000000");
    h[156] = type;
    if (type == '1' || type == '2') set(157, "/etc/passwd");
    set(257, std::string("ustar\0", 6) + "00");
    set(345, prefix);
    seal(h, 0);
    return h + content + std::string((512 - content.size() % 512) % 512, '\0');
}
inline const std::string kEnd(1024, '\0');
inline std::string index_of(int number) { return std::format(R"({{"schema": 1, "scale": 4, "pack": {}}})", number); }
inline std::string pack(int number, const std::map<std::string, std::string>& files) {
    std::string out;
    for (const auto& [name, content] : files) out += member(name, content);
    return out + member("index.json", index_of(number)) + kEnd;
}
} // namespace pc2::installer::test
