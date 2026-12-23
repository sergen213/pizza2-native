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

bool Art::open(const fs::path& dir, Done done, std::string& error) {
    std::ifstream in(dir / "index.json");
    if (!in) { error = "no index.json in " + dir.string(); return false; }
    const auto json = nlohmann::json::parse(in, nullptr, false);
    if (json.is_discarded() || !json.is_object()) { error = "index.json is not valid JSON"; return false; }
    if (!json.contains("schema") || json["schema"] != 1) { error = "index.json has an unknown schema"; return false; }
    dir_ = dir;
    const auto key = [](const std::string& s) {
        uint64_t v = 0;
        const auto r = std::from_chars(s.data(), s.data() + s.size(), v, 16);
        return r.ec == std::errc() && r.ptr == s.data() + s.size() ? v : 0;
    };
    const auto file = [](const nlohmann::json& e) -> std::string {
        if (!e.is_object() || !e.contains("file") || !e["file"].is_string()) return {};
        const fs::path p = e["file"].get<std::string>();
        if (p.is_absolute()) return {};
        for (const auto& part : p) if (part == "..") return {}; // art packs are data, they stay inside their directory
        return p.string();
    };
    const auto each = [&](const char* name, auto use) {
        if (!json.contains(name) || !json[name].is_object()) return;
        for (const auto& [k, v] : json[name].items()) if (const uint64_t h = key(k)) use(h, v);
    };
    each("images", [&](uint64_t h, const auto& v) { if (auto f = file(v); !f.empty()) images_[h] = std::move(f); });
    each("glyphs", [&](uint64_t h, const auto& v) { if (auto f = file(v); !f.empty()) glyphs_[h] = std::move(f); });
    const auto pieces = [&](const nlohmann::json& v, std::vector<WideArt>& out) {
        if (!v.is_array()) return;
        for (const auto& e : v) {
            WideArt w{file(e)};
            if (w.file.empty() || !e.contains("rect") || !e["rect"].is_array() || e["rect"].size() != 4) continue;
            float r[4]{};
            for (size_t i = 0; i < 4; ++i) if (e["rect"][i].is_number()) r[i] = e["rect"][i].get<float>();
            w.x = r[0]; w.y = r[1]; w.w = r[2]; w.h = r[3];
            if (w.w > 0 && w.h > 0) out.push_back(std::move(w));
        }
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
        pieces(v["scene"], m.scene);
        if (v.contains("overlay")) pieces(v["overlay"], m.overlay);
        if (m.split <= 0 || m.split >= 800 || m.scene.empty()) return;
        if (v.contains("replace") && v["replace"].is_object())
            for (const auto& [k, e] : v["replace"].items()) if (const uint64_t i = key(k)) if (auto f = file(e.is_string() ? nlohmann::json{{"file", e}} : e); !f.empty()) menu_images_[i] = std::move(f);
        menus_[h] = std::move(m);
    });
    done_ = std::move(done);
    for (int i = 0; i < 3; ++i) threads_.emplace_back([this](std::stop_token s) { run(s); });
    return true;
}
Art::~Art() {
    for (auto& t : threads_) t.request_stop();
    wake_.notify_all();
    threads_.clear();
}
void Art::request(uint64_t key, const std::string& file) {
    { std::lock_guard l(mutex_); queue_.emplace_back(key, file); }
    wake_.notify_one();
}
void Art::run(std::stop_token stop) {
    for (;;) {
        std::pair<uint64_t, std::string> job;
        {
            std::unique_lock l(mutex_);
            if (!wake_.wait(l, stop, [&] { return !queue_.empty(); })) return;
            job = std::move(queue_.front());
            queue_.pop_front();
        }
        formats::Image image;
        std::string error;
        if (!read_png(dir_ / job.second, image, error)) log::warn(log::Cat::Resources, "replacement art {}: {}", job.second, error);
        done_(job.first, std::move(image));
    }
}
} // namespace pc2::mirror
