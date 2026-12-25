// What the game remembers about itself: "key.value" -> type:hex bytes in an INI file, as it was in the registry of Windows.
#include "core/config.h"
#include "win32/internal.h"
#include <algorithm>
#include <mutex>

namespace pc2::win32 {
namespace {
constexpr const char* kOwnKey = "hive2/software\\software2000\\pizza connection 2";
constexpr uint32_t kBinary = 3;
std::mutex g_mutex;
IniFile g_file;
bool g_loaded = false;

IniFile& file() {
    if (!g_loaded) { g_file.load(g_options.registry_file); g_loaded = true; }
    return g_file;
}
std::vector<uint8_t> value_bytes(const std::string& v) {
    const auto colon = v.find(':');
    if (colon == v.npos) return {};
    const std::string_view hex = std::string_view(v).substr(colon + 1);
    const auto digit = [](char c) { return c <= '9' ? c - '0' : (c | 32) - 'a' + 10; };
    std::vector<uint8_t> bytes(hex.size() / 2);
    for (size_t i = 0; i < bytes.size(); ++i) bytes[i] = uint8_t(digit(hex[i * 2]) << 4 | digit(hex[i * 2 + 1]));
    return bytes;
}
std::string own_value(const char* name) { return std::string(kOwnKey) + "." + setting_name(name); }
} // namespace

std::string setting_name(std::string s) {
    for (char& c : s) if (c == '=' || c == '.' || c == '\n' || c == '[' || c == ']' || c == ';' || c == '#') c = '_'; else c = char(tolower(uint8_t(c)));
    return s;
}
bool has_key(const std::string& key) { const std::lock_guard l(g_mutex); return !file().get(key + "._key").empty(); }
void create_key(const std::string& key) { const std::lock_guard l(g_mutex); file().set(key + "._key", "1"); }
std::optional<SettingValue> read_value(const std::string& path) {
    const std::lock_guard l(g_mutex);
    const std::string v = file().get(path);
    if (v.find(':') == v.npos) return {};
    return SettingValue{uint32_t(std::atoi(v.c_str())), value_bytes(v)};
}
void write_value(const std::string& path, const SettingValue& value) {
    std::string v = std::to_string(value.type) + ":";
    for (const uint8_t b : value.bytes) v += std::format("{:02x}", b);
    const std::lock_guard l(g_mutex);
    file().set(path, v);
    if (!g_file.save(g_options.registry_file)) log::error(Cat::App, "cannot save {}", g_options.registry_file.string());
}

uint32_t read_setting(const char* name, void* to, uint32_t bytes) {
    const auto v = read_value(own_value(name));
    if (!v) return 0;
    const uint32_t n = std::min(bytes, uint32_t(v->bytes.size()));
    std::copy_n(v->bytes.begin(), n, static_cast<uint8_t*>(to));
    return n;
}
void write_setting(const char* name, const void* from, uint32_t bytes) {
    create_key(kOwnKey);
    const auto* const b = static_cast<const uint8_t*>(from);
    write_value(own_value(name), {kBinary, {b, b + bytes}});
}
void flush_settings() { const std::lock_guard l(g_mutex); if (g_loaded) g_file.save(g_options.registry_file); }
} // namespace pc2::win32
