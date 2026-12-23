#include "export.h"
#include <algorithm>
#include <atomic>
#include <format>
#include <fstream>
#include <mutex>
#include <thread>
#include "formats/animation.h"
#include "formats/data.h"
#include "formats/font.h"
#include "formats/picture.h"
#include "formats/png.h"

namespace pc2::assets {
namespace fs = std::filesystem;
using namespace formats;
namespace {
std::string quote(std::string_view text) {
    std::string out = "\"";
    for (const char c : text) {
        const auto u = uint8_t(c);
        if (c == '"' || c == '\\') { out += '\\'; out += c; }
        else if (u < 0x20) out += std::format("\\u{:04x}", u);
        else out += c;
    }
    return out += '"';
}

// Names come from a file: never let one leave the output directory.
bool safe_path(std::string_view name) {
    const fs::path p(name);
    return !name.empty() && p.is_relative() && name.find(':') == std::string_view::npos && std::ranges::none_of(p, [](const fs::path& part) { return part == ".."; });
}

bool write_file(const fs::path& path, Bytes data) {
    std::error_code ignored;
    fs::create_directories(path.parent_path(), ignored);
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
    return bool(out.flush());
}

struct Cell { int x = 0, y = 0; };
// Places images left to right in rows, in order, and copies them into one sheet.
Image pack_sheet(const std::vector<Image>& images, std::vector<Cell>& cells) {
    size_t area = 0;
    int width = 1;
    for (const Image& i : images) { area += size_t(i.width + 1) * size_t(i.height + 1); width = std::max(width, i.width); }
    int limit = 256;
    while (size_t(limit) * size_t(limit) < area && limit < 4096) limit *= 2;
    limit = std::max(limit, width);
    int x = 0, y = 0, row = 0, used = 1;
    for (const Image& i : images) {
        if (x && x + i.width > limit) { x = 0; y += row + 1; row = 0; }
        cells.push_back({x, y});
        used = std::max(used, x + i.width);
        row = std::max(row, i.height);
        x += i.width + 1;
    }
    Image sheet{used, std::max(1, y + row), {}};
    sheet.rgba.resize(size_t(sheet.width) * size_t(sheet.height));
    for (size_t n = 0; n < images.size(); ++n)
        for (int line = 0; line < images[n].height; ++line)
            std::copy_n(&images[n].rgba[size_t(line) * size_t(images[n].width)], images[n].width, &sheet.rgba[size_t(cells[n].y + line) * size_t(sheet.width) + size_t(cells[n].x)]);
    return sheet;
}

struct Writer {
    const Item& item;
    const fs::path& png_root;
    bool& drew;
    bool& failed;
    std::string json;

    void fail(std::string_view why) { failed = true; json += std::format(",\"error\":{}", quote(why)); }
    void png(const Image& image) {
        if (image.width == 0 || image.height == 0) { json += ",\"png\":null"; return; }
        const std::string relative = item.archive + "/" + item.name + ".png";
        json += std::format(",\"png\":{}", quote("png/" + relative));
        if (png_root.empty()) return;
        std::string error;
        std::error_code ignored;
        fs::create_directories((png_root / relative).parent_path(), ignored);
        if (write_png(png_root / relative, image, error)) drew = true;
        else fail(error);
    }
    void size(int w, int h, size_t frames) { json += std::format(",\"w\":{},\"h\":{},\"frames\":{}", w, h, frames); }

    void sprite() {
        std::string error;
        const auto s = parse_sprite(item.data, error);
        if (!s) return fail(error);
        size_t used = 0;
        const auto image = decode(s->pixels, s->colors, &used);
        const SpriteInfo& i = s->info;
        size(i.width, i.height, 1);
        json += std::format(",\"format\":\"{}\",\"flags\":{},\"x\":{},\"y\":{},\"canvas_w\":{},\"canvas_h\":{},\"key\":{}",
            layout(i), i.flags, i.x, i.y, i.canvas_width, i.canvas_height, s->pixels.key);
        if (!image) return fail("pixel data is malformed");
        if (used != s->pixels.data.size()) json += std::format(",\"unused_bytes\":{}", s->pixels.data.size() - used);
        json += std::format(",\"hash\":\"{:016x}\"", content_hash(s->pixels, s->colors));
        png(*image);
    }
    void picture(std::optional<Picture> p, const std::string& error) {
        if (!p) return fail(error);
        size(p->width, p->height, 1);
        json += std::format(",\"format\":\"{}\",\"hash\":\"{:016x}\"", p->bpp == 8 ? "indexed8" : std::format("bgr{}", p->bpp), content_hash(p->pixels(), p->colors()));
        if (const auto image = decode(p->pixels(), p->colors())) png(*image);
        else fail("pixel data is malformed");
    }
    void animation() {
        std::string error;
        const auto a = parse_animation(item.data, error);
        if (!a) return fail(error);
        std::vector<Image> images;
        int w = 0, h = 0;
        for (const AnimationFrame& f : a->frames) {
            auto image = decode(a->pixels(f), a->colors);
            if (!image) return fail(std::format("frame {} is malformed", images.size()));
            w = std::max(w, f.width);
            h = std::max(h, f.height);
            images.push_back(std::move(*image));
        }
        std::vector<Cell> cells;
        const Image sheet = pack_sheet(images, cells);
        size(w, h, images.size());
        json += std::format(",\"format\":\"{}\",\"flags\":{},\"canvas_w\":{},\"canvas_h\":{},\"key\":{},\"version\":{}",
            layout(a->info), a->info.flags, a->info.canvas_width, a->info.canvas_height, a->pixels({}).key, a->version);
        json += ",\"frame_fields\":[\"w\",\"h\",\"x\",\"y\",\"sheet_x\",\"sheet_y\",\"hash\"],\"frame_list\":[";
        uint64_t all = 0;
        for (size_t n = 0; n < images.size(); ++n) {
            const AnimationFrame& f = a->frames[n];
            const uint64_t hash = content_hash(a->pixels(f), a->colors);
            all = (all ^ hash) * 0x100000001b3u;
            json += std::format("{}[{},{},{},{},{},{},\"{:016x}\"]", n ? "," : "", f.width, f.height, f.x, f.y, cells[n].x, cells[n].y, hash);
        }
        json += std::format("],\"hash\":\"{:016x}\",\"sequences\":[", all);
        for (size_t n = 0; n < a->sequences.size(); ++n) {
            const AnimationSequence& s = a->sequences[n];
            json += std::format("{}{{\"name\":{},\"fps\":{},\"step\":[{},{}],\"segments\":[", n ? "," : "", quote(from_latin1(s.name)), s.fps, s.step_x, s.step_y);
            for (size_t k = 0; k < s.segments.size(); ++k) {
                const AnimationSegment& g = s.segments[k];
                json += std::format("{}[{},{},{},{}]", k ? "," : "", g.first, g.last, g.repeats, int(g.ping_pong));
            }
            json += "]}";
        }
        json += "]";
        png(sheet);
    }
    void font() {
        std::string error;
        const auto f = parse_font(item.data, error);
        if (!f) return fail(error);
        std::vector<Image> images;
        for (const Glyph& g : f->glyphs) {
            auto image = decode_glyph(g);
            if (!image) return fail(std::format("glyph {} is malformed", images.size()));
            images.push_back(std::move(*image));
        }
        std::vector<Cell> cells;
        const Image sheet = pack_sheet(images, cells);
        size(sheet.width, sheet.height, images.size());
        json += std::format(",\"format\":\"coverage4\",\"line_height\":{},\"baseline\":{},\"first_char\":{}", f->line_height, f->baseline, Font::kFirst);
        json += ",\"glyph_fields\":[\"w\",\"h\",\"x\",\"y\",\"advance\",\"sheet_x\",\"sheet_y\"],\"glyphs\":[";
        for (size_t n = 0; n < images.size(); ++n) {
            const Glyph& g = f->glyphs[n];
            json += std::format("{}[{},{},{},{},{},{},{}]", n ? "," : "", g.width, g.height, g.x, g.y, g.advance, cells[n].x, cells[n].y);
        }
        json += "]";
        png(sheet);
    }
    void data(std::string_view type) {
        std::string error;
        if (type == "wav") {
            if (const auto w = parse_wave(item.data, error))
                json += std::format(",\"format\":\"{}\",\"channels\":{},\"rate\":{},\"bits\":{},\"block_align\":{},\"samples\":{}",
                    w->format == 1 ? "pcm" : w->format == 0x11 ? "ima-adpcm" : std::format("wave-{}", w->format), w->channels, w->rate, w->bits, w->block_align, w->samples);
        } else if (type == "bik") {
            if (const auto b = parse_bink(item.data, error)) {
                size(b->width, b->height, b->frames);
                json += std::format(",\"format\":\"bink\",\"rate\":[{},{}],\"audio_tracks\":{}", b->rate, b->rate_divisor, b->audio_tracks);
            }
        } else if (type == "iso") {
            if (const auto m = parse_iso_map(item.data, error))
                json += std::format(",\"format\":\"iso-map\",\"columns\":{},\"rows\":{},\"tile\":[{},{}],\"cells\":{},\"nodes\":[{},{}],\"background\":{}",
                    m->columns, m->rows, m->tile_width, m->tile_height, m->tiles.size(), m->nodes[0].size(), m->nodes[1].size(), quote(from_latin1(m->background)));
        } else if (type == "sty") {
            if (const auto s = parse_iso_style(item.data, error))
                json += std::format(",\"format\":\"iso-style\",\"cells\":{},\"background\":{}", s->cells.size(), quote(from_latin1(s->background)));
        } else if (type == "ldf") {
            if (const auto l = parse_language(item.data, error)) json += std::format(",\"format\":\"string-table\",\"strings\":{}", l->size());
        } else if (type == "db") {
            if (const auto p = parse_palette_db(item.data, error)) json += std::format(",\"format\":\"palette-db\",\"palettes\":{}", p->size());
        } else if (type == "idx") {
            if (const auto i = parse_iso_index(item.data, error)) json += std::format(",\"format\":\"iso-index\",\"sprites\":{}", i->size());
        }
        if (!error.empty()) fail(error);
    }
    static std::string layout(const SpriteInfo& i) {
        return std::format("{}{}", i.bpp == 8 ? "indexed8" : "rgb555", i.flags & kAlpha ? "-alpha" : i.flags & kRle ? "-rle" : i.flags & kKeyed ? "-keyed" : "");
    }
};
} // namespace

std::string from_latin1(std::string_view text) {
    std::string out;
    for (const char c : text) {
        const auto u = uint8_t(c);
        if (u < 0x80) out += c;
        else { out += char(0xc0 | u >> 6); out += char(0x80 | (u & 0x3f)); }
    }
    return out;
}

std::string extension(std::string_view name) {
    std::string out = fs::path(name).extension().string();
    if (!out.empty()) out.erase(0, 1);
    std::ranges::transform(out, out.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; });
    return out;
}

std::string describe(const Item& item, const fs::path& png_root, bool& drew, bool& failed) {
    const std::string type = extension(item.name);
    Writer w{item, png_root, drew, failed, std::format("{{\"archive\":{},\"name\":{},\"type\":{},\"size\":{}", quote(item.archive), quote(item.name), quote(type), item.data.size())};
    std::string error;
    if (type == "spr") w.sprite();
    else if (type == "ani") w.animation();
    else if (type == "fnt") w.font();
    else if (type == "tga") { auto p = decode_tga(item.data, error); w.picture(std::move(p), error); }
    else if (type == "pcx") { auto p = decode_pcx(item.data, error); w.picture(std::move(p), error); }
    else w.data(type);
    return w.json += "}";
}

ExportSummary export_items(const std::vector<Item>& items, const fs::path& out, const ExportOptions& options, std::string& error) {
    std::vector<std::string> lines(options.index ? items.size() : 0);
    std::atomic<size_t> next = 0, images = 0, failures = 0;
    const fs::path png_root = options.png ? out / "png" : fs::path();
    std::mutex report;
    auto work = [&] {
        for (size_t i; (i = next++) < items.size();) {
            const Item& item = items[i];
            bool drew = false, failed = false;
            if (!safe_path(item.name)) failed = true;
            else {
                if (options.raw && !write_file(out / "raw" / item.archive / item.name, item.data)) failed = true;
                if (options.png || options.index) {
                    std::string line = describe(item, png_root, drew, failed);
                    if (options.index) lines[i] = std::move(line);
                }
            }
            images += drew;
            if (failed) {
                ++failures;
                const std::scoped_lock lock(report);
                error += std::format("{}/{}\n", item.archive, item.name);
            }
        }
    };
    {
        std::vector<std::jthread> pool;
        for (unsigned n = 0; n < std::max(1u, std::thread::hardware_concurrency()); ++n) pool.emplace_back(work);
    }
    if (options.index) {
        std::string json = "{\"schema\":1,\"entries\":[\n";
        bool first = true;
        for (const std::string& line : lines) {
            if (line.empty()) continue;
            if (!first) json += ",\n";
            first = false;
            json += line;
        }
        json += "\n]}\n";
        if (!write_file(out / "index.json", {reinterpret_cast<const uint8_t*>(json.data()), json.size()})) { ++failures; error += "index.json\n"; }
    }
    return {items.size(), images, failures};
}
} // namespace pc2::assets
