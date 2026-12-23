#include "installer/internal.h"
#include <format>
#include <fstream>
#include <iterator>
#include <nlohmann/json.hpp>
#include "core/atomic_file.h"
#include "core/log.h"

namespace pc2::installer::detail {
namespace {
using json = nlohmann::ordered_json;
constexpr std::string_view kFormat = "pizza2-native-manifest";
constexpr int kFormatVersion = 1;

json load_json(const fs::path& p) {
    std::ifstream in(p, std::ios::binary);
    if (!in) return json(json::value_t::discarded);
    const std::string text{std::istreambuf_iterator<char>(in), {}};
    return json::parse(text, nullptr, false);
}
std::string dump(const json& j) { return j.dump(1, ' ', false, json::error_handler_t::replace) + "\n"; }
std::string text(const json& j, const char* key) {
    const auto it = j.is_object() ? j.find(key) : j.end();
    return it != j.end() && it->is_string() ? it->get<std::string>() : std::string();
}
uint64_t number(const json& j, const char* key) {
    const auto it = j.is_object() ? j.find(key) : j.end();
    return it != j.end() && it->is_number_unsigned() ? it->get<uint64_t>() : 0;
}
std::vector<std::string> strings(const json& j, const char* key) {
    std::vector<std::string> out;
    if (const auto it = j.is_object() ? j.find(key) : j.end(); it != j.end() && it->is_array())
        for (const auto& v : *it)
            if (v.is_string()) out.push_back(v.get<std::string>());
    return out;
}
fs::path registry_file(const Paths& p) { return p.data / "installations.json"; }
} // namespace

std::string to_json(const Manifest& m) {
    json files = json::array();
    for (const auto& f : m.files) files.push_back({{"path", f.path}, {"size", f.size}, {"sha256", f.digest}});
    return dump({
        {"format", kFormat},
        {"format_version", kFormatVersion},
        {"tool_version", m.tool_version},
        {"imported_at", m.imported_at},
        {"id", m.id},
        {"version", {{"id", m.version.id}, {"label", m.version.label}, {"source", m.version.source}, {"exe_sha256", m.version.exe_sha256}}},
        {"installer", {{"name", m.installer_name}, {"path", m.installer_path}, {"size", m.installer_size}, {"sha256", m.installer_sha256}, {"setup_version", m.setup_version}, {"build_id", m.build_id}, {"inno_version", m.inno_version}, {"languages", m.languages}}},
        {"files", std::move(files)},
    });
}

std::optional<Manifest> load_manifest(const fs::path& game_dir) {
    const json j = load_json(game_dir / kManifestName);
    if (!j.is_object() || text(j, "format") != kFormat || number(j, "format_version") != kFormatVersion) return std::nullopt;
    const json version = j.value("version", json::object()), installer = j.value("installer", json::object()), files = j.value("files", json::array());
    Manifest m;
    m.id = text(j, "id");
    m.imported_at = text(j, "imported_at");
    m.tool_version = text(j, "tool_version");
    m.version = {text(version, "id"), text(version, "label"), text(version, "source"), text(version, "exe_sha256"), false};
    m.installer_name = text(installer, "name");
    m.installer_path = text(installer, "path");
    m.installer_sha256 = text(installer, "sha256");
    m.installer_size = number(installer, "size");
    m.setup_version = text(installer, "setup_version");
    m.build_id = text(installer, "build_id");
    m.inno_version = text(installer, "inno_version");
    m.languages = strings(installer, "languages");
    if (!files.is_array() || files.empty()) return std::nullopt;
    for (const auto& f : files) {
        FileEntry e{text(f, "path"), number(f, "size"), text(f, "sha256")};
        // A manifest that was edited or torn is worthless as a whole: repair must not trust half of it.
        if (!is_safe_relative(e.path) || e.digest.size() != 64) return std::nullopt;
        m.files.push_back(std::move(e));
    }
    return m;
}

Registry load_registry(const Paths& p) {
    const json j = load_json(registry_file(p));
    return {strings(j, "import_roots"), strings(j, "directories")};
}
bool save_registry(const Paths& p, const Registry& r) {
    return write_file_atomic(registry_file(p), dump({{"import_roots", r.import_roots}, {"directories", r.directories}}));
}
} // namespace pc2::installer::detail
