#pragma once
// Saved games that are not on the disk. Both copies of a comparison run at the same time and would share the real ones. And the original
// converts the times of files with its own C library, which sets up its time zone and takes memory for that. These files have no times.
#include "sim/view_town_ports.h"
#include "views.h"
#include <cstring>
#include <format>
#include <string>
#include <string_view>
#include <vector>

namespace pc2::live {
struct SavedFile { std::string name; sim::SaveHead head; };
inline std::vector<SavedFile> g_files;
inline const SavedFile* find_file(std::string path) {
    path = path.substr(path.rfind('\\') + 1);
    for (const SavedFile& f : g_files) if (f.name == path) return &f;
    return nullptr;
}
inline void make_files(int32_t count) {
    g_files.clear();
    for (int32_t i = 0; i < count; ++i) {
        SavedFile f{std::format("{}_{:03}.piz", i % 5 == 4 ? "auto" : "save", i), {}};
        std::snprintf(f.head.title, sizeof f.head.title, "Game %d", i);
        std::strcpy(f.head.company, "A company");
        std::strcpy(f.head.player, "Somebody");
        f.head.companies = uint8_t(1 + i % 5);
        f.head.hour = i % 24; f.head.minute = i; f.head.quarter = i % 4; f.head.year = 2000 + i / 4;
        f.head.saved_at = {2020, uint16_t(1 + i * 7 % 12), 3, uint16_t(1 + i), 14, 5, 6, 0};
        f.head.magic = i == 2 ? 0 : sim::SaveHead::kMagic;
        g_files.push_back(f);
    }
}
struct FileSearch { std::string prefix; size_t next; };
inline FileSearch g_search;
inline uint32_t next_found(uint32_t data) {
    for (; g_search.next < g_files.size(); ++g_search.next) if (g_files[g_search.next].name.starts_with(g_search.prefix)) {
        std::strcpy(guest::ptr<char>(data + 0x2c), g_files[g_search.next++].name.c_str());
        return 1;
    }
    return 0;
}
inline uint32_t find_first(uint32_t pattern, uint32_t data) {
    std::string p = guest::ptr<char>(pattern);
    p = p.substr(p.rfind('\\') + 1);
    g_search = {p.substr(0, p.find('*')), 0};
    return next_found(data) ? 0x77 : 0xffffffff;
}
// In both copies, at the begin of a script.
inline void serve_files(int32_t count) {
    make_files(count);
    // The archives of the game use the same functions.
    static guest::addr open, read, close;
    static constexpr uint32_t kMostFiles = 0x1000;
    open = guest::hook(0x54dfe0, "fopen", [](guest::Call& c) {
        const std::string_view path = guest::ptr<char>(c.args[0]);
        const SavedFile* const f = find_file(std::string(path));
        c.r.eax = !path.starts_with("save\\") ? guest::call(open, {c.args[0], c.args[1]}) : f ? uint32_t(f - g_files.data()) + 1 : 0;
    }, 0, 6);
    read = guest::hook(0x54e978, "fread", [](guest::Call& c) {
        if (c.args[3] >= kMostFiles) c.r.eax = guest::call(read, {c.args[0], c.args[1], c.args[2], c.args[3]});
        else std::memcpy(guest::ptr<uint8_t>(c.args[0]), &g_files[c.args[3] - 1].head, c.args[1] * c.args[2]), c.r.eax = c.args[2];
    }, 0, 7);
    close = guest::hook(0x54dee4, "fclose", [](guest::Call& c) { c.r.eax = c.args[0] >= kMostFiles ? guest::call(close, {c.args[0]}) : 0; }, 0, 5);
    guest::ref<guest::addr>(0x55c070) = guest::stdcall_thunk<+[](uint32_t p, uint32_t d) { return find_first(p, d); }>("FindFirstFileA");
    guest::ref<guest::addr>(0x55c06c) = guest::stdcall_thunk<+[](uint32_t, uint32_t d) { return next_found(d); }>("FindNextFileA");
    guest::ref<guest::addr>(0x55c0b0) = guest::stdcall_thunk<+[](uint32_t) { return 1u; }>("FindClose");
}
// The same for files that a script writes itself: the real ones, only without times. In both copies, at the begin of a script.
inline void hide_file_times() {
    static constexpr uint32_t kTimes = 0x04, kTimesBytes = 0x18;                        // WIN32_FIND_DATA: created, read, written
    static guest::addr first, next;
    guest::addr &first_import = guest::ref<guest::addr>(0x55c070), &next_import = guest::ref<guest::addr>(0x55c06c);
    first = first_import, next = next_import;
    static constexpr auto forget = [](uint32_t data) { std::memset(guest::ptr(data + kTimes), 0, kTimesBytes); };
    first_import = guest::stdcall_thunk<+[](uint32_t pattern, uint32_t data) { const uint32_t r = guest::call(first, {pattern, data}); if (r != 0xffffffff) forget(data); return r; }>("FindFirstFileA");
    next_import = guest::stdcall_thunk<+[](uint32_t search, uint32_t data) { const uint32_t r = guest::call(next, {search, data}); if (r) forget(data); return r; }>("FindNextFileA");
}
} // namespace pc2::live
