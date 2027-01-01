#include "mirror/art.h"
#include "core/log.h"
#include <png.h>
#include <charconv>
#include <cstring>
#include <fstream>
#include <nlohmann/json.hpp>

namespace fs = std::filesystem;
namespace pc2::mirror {
uint64_t glyph_hash(int width, int height, const uint8_t* data, size_t size, size_t* bytes) {
    std::vector<uint8_t> units;
    units.reserve(size_t(width * height) * 2);
    size_t at = 0;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width;) {
            if (at >= size) return 0;
            const uint8_t n = data[at++];
            if (n) { units.push_back(uint8_t(n * 4)); units.push_back(1); ++x; }
            else {
                if (at >= size) return 0;
                units.push_back(0); units.push_back(data[at]);
                x += data[at++];
            }
        }
    if (bytes) *bytes = at;
    uint16_t table[256] = {0, 0x7fff};
    formats::Colors colors;
    colors.table = table;
    return formats::content_hash({formats::kAlpha, 8, width, height, 0, units}, colors);
}

bool read_png(const fs::path& file, formats::Image& out, std::string& error) {
    png_image png{};
    png.version = PNG_IMAGE_VERSION;
    if (!png_image_begin_read_from_file(&png, file.c_str())) { error = png.message; return false; }
    png.format = PNG_FORMAT_RGBA;
    if (png.width > 16384 || png.height > 16384) { png_image_free(&png); error = "larger than 16384 pixels"; return false; }
    out.width = int(png.width); out.height = int(png.height);
    out.rgba.resize(size_t(png.width) * png.height);
    if (!png_image_finish_read(&png, nullptr, out.rgba.data(), 0, nullptr)) { error = png.message; out = {}; return false; }
    return true;
}

namespace {
bool read_index(const fs::path& dir, nlohmann::json& json, std::string& error) {
    std::ifstream in(dir / "index.json");
    if (!in) { error = "no index.json in " + dir.string(); return false; }
    json = nlohmann::json::parse(in, nullptr, false);
    if (json.is_discarded() || !json.is_object()) { error = "index.json is not valid JSON"; return false; }
    if (!json.contains("schema") || json["schema"] != 1) { error = "index.json has an unknown schema"; return false; }
    return true;
}
std::string file_of(const nlohmann::json& e, const char* key = "file") {
    if (!e.is_object() || !e.contains(key) || !e[key].is_string()) return {};
    const fs::path p = e[key].get<std::string>();
    if (p.is_absolute()) return {};
    for (const auto& part : p) if (part == "..") return {}; // art packs are data, they stay inside their directory
    return p.string();
}
bool place(const nlohmann::json& e, WideArt& w) {
    w.file = file_of(e);
    if (w.file.empty() || !e.contains("rect") || !e["rect"].is_array() || e["rect"].size() != 4) return false;
    float r[4]{};
    for (size_t i = 0; i < 4; ++i) if (e["rect"][i].is_number()) r[i] = e["rect"][i].get<float>();
    w.x = r[0]; w.y = r[1]; w.w = r[2]; w.h = r[3];
    return w.w > 0 && w.h > 0;
}
} // namespace

std::map<std::string, std::vector<SceneArt>> read_scenes(const fs::path& dir) {
    std::map<std::string, std::vector<SceneArt>> out;
    nlohmann::json json;
    std::string error;
    if (!read_index(dir, json, error) || !json.contains("scenes") || !json["scenes"].is_object()) return out;
    for (const auto& [name, list] : json["scenes"].items()) {
        if (!list.is_array()) continue;
        std::vector<SceneArt> scene;
        for (const auto& e : list) if (SceneArt a; place(e, a.art) && !(a.base = file_of(e, "base")).empty()) scene.push_back(std::move(a));
        if (!scene.empty() && scene.size() == list.size()) out[name] = std::move(scene);
    }
    return out;
}

bool Art::open(const fs::path& dir, Done done, std::string& error) {
    nlohmann::json json;
    if (!read_index(dir, json, error)) return false;
    dir_ = dir;
    const auto key = [](const std::string& s) {
        uint64_t v = 0;
        const auto r = std::from_chars(s.data(), s.data() + s.size(), v, 16);
        return r.ec == std::errc() && r.ptr == s.data() + s.size() ? v : 0;
    };
    const auto file = [](const nlohmann::json& e) { return file_of(e); };
    const auto each = [&](const char* name, auto use) {
        if (!json.contains(name) || !json[name].is_object()) return;
        for (const auto& [k, v] : json[name].items()) if (const uint64_t h = key(k)) use(h, v);
    };
    each("images", [&](uint64_t h, const auto& v) {
        auto f = file(v);
        if (f.empty()) return;
        if (v.contains("object") && v["object"].is_boolean() && v["object"].template get<bool>()) objects_.insert(f);
        images_[h] = std::move(f);
    });
    each("glyphs", [&](uint64_t h, const auto& v) { if (auto f = file(v); !f.empty()) glyphs_[h] = std::move(f); });
    each("grounds", [&](uint64_t h, const auto& v) { if (auto f = file(v); !f.empty()) grounds_[h] = std::move(f); });
    each("towns", [&](uint64_t h, const auto& v) {
        if (v.is_array()) for (const auto& e : v) if (const uint64_t i = e.is_string() ? key(e.template get<std::string>()) : 0) towns_[h].push_back(i);
    });
    const auto pieces = [&](const nlohmann::json& v, std::vector<WideArt>& out) {
        if (!v.is_array()) return;
        for (const auto& e : v) if (WideArt w; place(e, w)) out.push_back(std::move(w));
    };
    each("wide", [&](uint64_t h, const auto& v) {
        std::vector<WideArt> w;
        pieces(v, w);
        if (!w.empty()) wide_[h] = std::move(w);
    });
    each("menus", [&](uint64_t h, const auto& v) {
        if (!v.is_object() || !v.contains("split") || !v["split"].is_number_integer() || !v.contains("scene")) return;
        MenuArt m;
        m.split = v["split"].template get<int>();
        m.live = v.contains("live") && v["live"].is_boolean() && v["live"].template get<bool>();
        pieces(v["scene"], m.scene);
        if (v.contains("overlay")) pieces(v["overlay"], m.overlay);
        if (m.split <= 0 || m.split >= 800 || m.scene.empty()) return;
        if (v.contains("replace") && v["replace"].is_object())
            for (const auto& [k, e] : v["replace"].items()) if (const uint64_t i = key(k)) if (auto f = file(e.is_string() ? nlohmann::json{{"file", e}} : e); !f.empty()) { m.replace.emplace_back(i, f); menu_images_[i] = std::move(f); }
        menus_[h] = std::move(m);
    });
    if (json.contains("pages") && json["pages"].is_array()) for (const auto& e : json["pages"]) if (e.is_string()) pages_.insert(e.get<std::string>());
    done_ = std::move(done);
    for (int i = 0; i < 3; ++i) threads_.emplace_back([this](std::stop_token s) { run(s); });
    return true;
}
Art::~Art() {
    for (auto& t : threads_) t.request_stop();
    wake_.notify_all();
    threads_.clear();
}
void Art::request(uint64_t key, const std::string& file, bool as_pixels, int side) {
    { std::lock_guard l(mutex_); queue_.push_back({key, file, as_pixels, side}); }
    wake_.notify_one();
}
uint64_t Art::discard_requests() {
    std::lock_guard l(mutex_);
    queue_.clear();
    return ++generation_;
}
void Art::run(std::stop_token stop) {
    for (;;) {
        Job job;
        uint64_t generation;
        {
            std::unique_lock l(mutex_);
            if (!wake_.wait(l, stop, [&] { return !queue_.empty(); })) return;
            job = std::move(queue_.front());
            queue_.pop_front();
            generation = generation_;
        }
        ArtPicture picture;
        std::string error;
        const fs::path file = dir_ / job.file;
        const bool blocks = file.extension() != ".png";
        if (!(blocks ? formats::read_blocks(file, picture.blocks, error) : read_png(file, picture.image, error))) log::warn(log::Cat::Resources, "replacement art {}: {}", job.file, error);
        if (job.side) {
            formats::leave_out_levels(picture.blocks, job.side);
            if (const formats::Image& m = picture.image; std::max(m.width, m.height) > job.side) {
                log::warn(log::Cat::Resources, "replacement art {}: {}x{} is too large for the graphics card", job.file, m.width, m.height);
                picture = {};
            }
        }
        if (blocks && job.as_pixels) { picture.image = formats::decode_blocks(picture.blocks); picture.blocks = {}; }
        picture.generation = generation;
        done_(job.key, std::move(picture));
    }
}
} // namespace pc2::mirror
