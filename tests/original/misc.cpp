// gdi32, advapi32, ole32, comctl32 and comdlg32.
#include "system.h"
#include <algorithm>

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

// ---- advapi32: the file of src/win32/settings.cpp ---------------------------------------------------------
constexpr uint32_t kHives = 0x80000000;
class KeyObject final : public Object { public: explicit KeyObject(std::string p) : path(std::move(p)) {} std::string path; };
std::string key_path(uint32_t root, const char* sub) {
    std::string base;
    if (root >= kHives) base = "hive" + std::to_string(root - kHives);
    else if (auto k = handles().as<KeyObject>(root)) base = k->path;
    return sub && *sub ? base + "/" + setting_name(sub) : base;
}
std::string value_path(uint32_t key, const char* name) { return key_path(key, nullptr) + "." + setting_name(name ? name : "@"); }
uint32_t RegOpenKeyExA(uint32_t root, const char* sub, uint32_t, uint32_t, uint32_t* out) {
    const std::string p = key_path(root, sub);
    if (!has_key(p)) return 2;
    *out = handles().add(new KeyObject(p));
    return 0;
}
uint32_t RegCreateKeyA(uint32_t root, const char* sub, uint32_t* out) {
    const std::string p = key_path(root, sub);
    create_key(p);
    *out = handles().add(new KeyObject(p));
    return 0;
}
uint32_t RegCloseKey(uint32_t k) { if (k < kHives) handles().close(k); return 0; }
uint32_t RegQueryValueExA(uint32_t k, const char* name, uint32_t, uint32_t* type, uint8_t* data, uint32_t* size) {
    const auto v = read_value(value_path(k, name));
    if (!v) return 2;
    const auto n = uint32_t(v->bytes.size());
    if (type) *type = v->type;
    if (!data) { if (size) *size = n; return 0; }
    if (!size || *size < n) { if (size) *size = n; return 234; }
    std::ranges::copy(v->bytes, data);
    *size = n;
    return 0;
}
uint32_t RegSetValueExA(uint32_t k, const char* name, uint32_t, uint32_t type, const uint8_t* data, uint32_t size) {
    write_value(value_path(k, name), {type, {data, data + size}});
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
void InitCommonControls() {}
uint32_t GetSaveFileNameA(uint8_t* ofn) { // developer dialog behind a debug key; accept the proposed name
    const char* name = ptr<char>(ref<uint32_t>(to_guest(ofn) + 28));
    return name && *name;
}
} // namespace

void register_misc() {
    PC2_EXPORT("gdi32", GetDeviceCaps); PC2_EXPORT("gdi32", GetStockObject); PC2_EXPORT("gdi32", SelectObject); PC2_EXPORT("gdi32", DeleteObject);
    PC2_EXPORT("gdi32", CreateCompatibleDC); PC2_EXPORT("gdi32", DeleteDC); PC2_EXPORT("gdi32", BitBlt);
    PC2_EXPORT("advapi32", RegOpenKeyExA); PC2_EXPORT("advapi32", RegCreateKeyA); PC2_EXPORT("advapi32", RegCloseKey); PC2_EXPORT("advapi32", RegQueryValueExA); PC2_EXPORT("advapi32", RegSetValueExA);
    PC2_EXPORT("ole32", CoInitialize); PC2_EXPORT("ole32", CoUninitialize); PC2_EXPORT("ole32", CoCreateInstance);
    export_symbol("comctl32", "#17", stdcall_thunk<InitCommonControls>("InitCommonControls"));
    PC2_EXPORT("comdlg32", GetSaveFileNameA);
}
} // namespace pc2::win32
