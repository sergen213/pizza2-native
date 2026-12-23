// gdi32, advapi32 (registry file), ole32, winmm, comctl32 and comdlg32.
#include "core/config.h"
#include "win32/internal.h"
#include <mutex>

namespace pc2::win32 {
namespace {
// ---- gdi32: only device facts matter; the DIB path (0x539980) is never taken ----------------------------
uint32_t GetDeviceCaps(uint32_t, uint32_t i) {
    switch (i) { case 8: return uint32_t(g_options.screen_width); case 10: return uint32_t(g_options.screen_height); case 12: return 16; case 14: return 1; case 88: case 90: return 96; default: return 0; }
}
uint32_t GetStockObject(uint32_t i) { return 0x1900010 + i; }
uint32_t SelectObject(uint32_t, uint32_t) { return 0x1900011; }
uint32_t DeleteObject(uint32_t) { return 1; }
uint32_t CreateCompatibleDC(uint32_t) { return 0x31002; }
uint32_t DeleteDC(uint32_t) { return 1; }
uint32_t BitBlt(uint32_t, int32_t, int32_t, int32_t, int32_t, uint32_t, int32_t, int32_t, uint32_t) { return 1; }

// ---- registry: "key\value" -> type:hex bytes in an INI file ---------------------------------------------
constexpr uint32_t kHives = 0x80000000;
class KeyObject final : public Object { public: explicit KeyObject(std::string p) : path(std::move(p)) {} std::string path; };
std::mutex g_reg_mutex;
IniFile g_registry;
bool g_reg_loaded = false, g_reg_dirty = false;

std::string clean(std::string s) { for (char& c : s) if (c == '=' || c == '.' || c == '\n' || c == '[' || c == ']' || c == ';' || c == '#') c = '_'; else c = char(tolower(uint8_t(c))); return s; }
std::string key_path(uint32_t root, const char* sub) {
    std::string base;
    if (root >= kHives) base = "hive" + std::to_string(root - kHives);
    else if (auto k = handles().as<KeyObject>(root)) base = k->path;
    return sub && *sub ? base + "/" + clean(sub) : base;
}
IniFile& registry() {
    if (!g_reg_loaded) { g_registry.load(g_options.registry_file); g_reg_loaded = true; }
    return g_registry;
}
uint32_t RegOpenKeyExA(uint32_t root, const char* sub, uint32_t, uint32_t, uint32_t* out) {
    std::lock_guard l(g_reg_mutex);
    const std::string p = key_path(root, sub);
    if (registry().get(p + "._key").empty()) return 2;
    *out = handles().add(new KeyObject(p));
    return 0;
}
uint32_t RegCreateKeyA(uint32_t root, const char* sub, uint32_t* out) {
    std::lock_guard l(g_reg_mutex);
    const std::string p = key_path(root, sub);
    registry().set(p + "._key", "1");
    *out = handles().add(new KeyObject(p));
    return 0;
}
uint32_t RegCloseKey(uint32_t k) { if (k < kHives) handles().close(k); return 0; }
uint32_t RegQueryValueExA(uint32_t k, const char* name, uint32_t, uint32_t* type, uint8_t* data, uint32_t* size) {
    std::lock_guard l(g_reg_mutex);
    const std::string v = registry().get(key_path(k, nullptr) + "." + clean(name ? name : "@"));
    const auto colon = v.find(':');
    if (colon == v.npos) return 2;
    const std::string_view hex = std::string_view(v).substr(colon + 1);
    const uint32_t n = uint32_t(hex.size() / 2);
    if (type) *type = uint32_t(std::atoi(v.c_str()));
    if (!data) { if (size) *size = n; return 0; }
    if (!size || *size < n) { if (size) *size = n; return 234; }
    const auto digit = [](char c) { return c <= '9' ? c - '0' : (c | 32) - 'a' + 10; };
    for (uint32_t i = 0; i < n; ++i) data[i] = uint8_t(digit(hex[i * 2]) << 4 | digit(hex[i * 2 + 1]));
    *size = n;
    return 0;
}
uint32_t RegSetValueExA(uint32_t k, const char* name, uint32_t, uint32_t type, const uint8_t* data, uint32_t size) {
    std::lock_guard l(g_reg_mutex);
    std::string v = std::to_string(type) + ":";
    for (uint32_t i = 0; i < size; ++i) v += std::format("{:02x}", data[i]);
    registry().set(key_path(k, nullptr) + "." + clean(name ? name : "@"), v);
    if (!g_registry.save(g_options.registry_file)) log::error(Cat::App, "cannot save {}", g_options.registry_file.string());
    return 0;
}

// ---- ole32 -------------------------------------------------------------------------------------------------
uint32_t CoInitialize(uint32_t) { return 0; }
void CoUninitialize() {}
uint32_t CoCreateInstance(const uint32_t* clsid, uint32_t, uint32_t, const uint32_t*, uint32_t* out) {
    if (clsid[0] == 0x47d4d946) { *out = create_direct_sound(); return 0; }
    *out = 0;
    log::warn(Cat::Compat, "CoCreateInstance of unknown class {:08x}", clsid[0]);
    return 0x80040154; // REGDB_E_CLASSNOTREG
}
uint32_t timeGetTime() { return now_ms(); }
void InitCommonControls() {}
uint32_t GetSaveFileNameA(uint8_t* ofn) { // developer dialog behind a debug key; accept the proposed name
    const char* name = ptr<char>(ref<uint32_t>(to_guest(ofn) + 28));
    return name && *name;
}
} // namespace

void flush_registry() { std::lock_guard l(g_reg_mutex); if (g_reg_loaded) g_registry.save(g_options.registry_file); }

void register_misc() {
    PC2_EXPORT("gdi32", GetDeviceCaps); PC2_EXPORT("gdi32", GetStockObject); PC2_EXPORT("gdi32", SelectObject); PC2_EXPORT("gdi32", DeleteObject);
    PC2_EXPORT("gdi32", CreateCompatibleDC); PC2_EXPORT("gdi32", DeleteDC); PC2_EXPORT("gdi32", BitBlt);
    PC2_EXPORT("advapi32", RegOpenKeyExA); PC2_EXPORT("advapi32", RegCreateKeyA); PC2_EXPORT("advapi32", RegCloseKey); PC2_EXPORT("advapi32", RegQueryValueExA); PC2_EXPORT("advapi32", RegSetValueExA);
    PC2_EXPORT("ole32", CoInitialize); PC2_EXPORT("ole32", CoUninitialize); PC2_EXPORT("ole32", CoCreateInstance);
    PC2_EXPORT("winmm", timeGetTime);
    export_ordinal("comctl32", 17, stdcall_thunk<InitCommonControls>("InitCommonControls"));
    PC2_EXPORT("comdlg32", GetSaveFileNameA);
}
} // namespace pc2::win32
