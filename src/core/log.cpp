#include "core/log.h"
#include <atomic>
#include <chrono>
#include <cstdio>
#include <mutex>

namespace pc2::log {
namespace {
std::atomic<Level> g_level{Level::Info};
std::mutex g_mutex;
std::FILE* g_file = nullptr;
const auto g_start = std::chrono::steady_clock::now();
constexpr const char* kLevels[] = {"trace", "debug", "info", "warn", "error", "off"};
constexpr const char* kCats[] = {"app", "installer", "filesystem", "compat", "renderer", "input", "audio", "video", "resources", "timing", "simulation", "saves", "localization", "performance"};
} // namespace

void set_level(Level l) { g_level = l; }
bool set_level(std::string_view name) {
    for (int i = 0; i < 6; ++i)
        if (name == kLevels[i]) { g_level = Level(i); return true; }
    return false;
}
void open_file(const std::filesystem::path& p) {
    std::error_code ec;
    std::filesystem::create_directories(p.parent_path(), ec);
    std::filesystem::rename(p, p.string() + ".1", ec);
    std::lock_guard lock(g_mutex);
    if (g_file) std::fclose(g_file);
    g_file = std::fopen(p.c_str(), "we");
}
bool enabled(Level l) { return l >= g_level.load(std::memory_order_relaxed); }
void write(Level l, Cat c, std::string_view text) {
    const double t = std::chrono::duration<double>(std::chrono::steady_clock::now() - g_start).count();
    const auto line = std::format("[{:10.4f}] {:5} {:12} {}\n", t, kLevels[int(l)], kCats[int(c)], text);
    std::lock_guard lock(g_mutex);
    std::fwrite(line.data(), 1, line.size(), stderr);
    if (g_file) { std::fwrite(line.data(), 1, line.size(), g_file); std::fflush(g_file); }
}
} // namespace pc2::log
