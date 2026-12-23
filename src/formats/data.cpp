#include "formats/data.h"
#include <algorithm>

namespace pc2::formats {
std::optional<std::vector<std::string_view>> parse_language(Bytes file, std::string& error) {
    Reader r(file);
    const auto count = r.read<uint32_t>();
    const Bytes text = r.take(r.remaining());
    if (!r.ok() || count > text.size()) { error = "string table is truncated"; return {}; }
    std::vector<std::string_view> out;
    out.reserve(count);
    for (size_t at = 0; out.size() < count;) {
        const std::string_view s = fixed_text(text.subspan(at));
        if (at + s.size() >= text.size()) { error = "string table is truncated"; return {}; }
        out.push_back(s);
        at += s.size() + 1;
    }
    return out;
}

std::optional<std::vector<Bytes>> parse_palette_db(Bytes file, std::string& error) {
    Reader r(file);
    const auto count = r.read<uint32_t>();
    if (!r.ok() || count > r.remaining() / 768) { error = "palette database is truncated"; return {}; }
    std::vector<Bytes> out(count);
    for (Bytes& p : out) p = r.take(768);
    return out;
}

std::optional<std::vector<IsoSprite>> parse_iso_index(Bytes file, std::string& error) {
    auto fail = [&] { error = "map sprite index is truncated"; return std::nullopt; };
    Reader r(file);
    const auto count = r.read<uint32_t>();
    if (!r.ok() || count > r.remaining() / 67) return fail();
    std::vector<IsoSprite> out(count);
    for (IsoSprite& s : out) {
        s.kind = r.read<uint8_t>();
        s.name = fixed_text(r.take(50));
        s.light = r.read<uint32_t>() == 1;
        s.shadow = r.read<uint32_t>() == 1;
        s.glow = r.read<uint32_t>() == 1;
        const auto animations = r.read<int32_t>();
        if (!r.ok() || animations > int64_t(r.remaining() / 69)) return fail();
        for (int32_t i = 0; i < animations; ++i) {
            IsoAnimation a;
            a.fields = r.read<std::array<uint8_t, 4>>();
            r.skip(15);
            a.name = fixed_text(r.take(50));
            s.animations.push_back(std::move(a));
        }
    }
    return out;
}

std::optional<IsoMap> parse_iso_map(Bytes file, std::string& error) {
    auto fail = [&](std::string_view what) { error = what; return std::nullopt; };
    Reader r(file);
    const auto header = r.read<std::array<int32_t, 14>>();
    r.skip(24); // four values the engine overwrites, then two flags
    IsoMap map;
    map.background = fixed_text(r.take(30));
    r.skip(6);
    const auto counts = r.read<std::array<uint32_t, 2>>();
    if (!r.ok()) return fail("map header is truncated");
    const bool has_names = header[1] == 0;
    map.tile_width = header[2];
    map.tile_height = header[3];
    map.columns = header[6];
    map.rows = header[7];
    if (map.columns <= 0 || map.rows <= 0 || map.columns > 4096 || map.rows > 4096) return fail("map dimensions are out of range");
    for (int list = 0; list < 2; ++list) {
        if (counts[list] > r.remaining() / 34) return fail("map node table is truncated");
        for (uint32_t i = 0; i < counts[list]; ++i) {
            IsoPathNode n;
            n.used = r.read<uint8_t>();
            n.id = r.read<uint16_t>();
            n.type = r.read<uint8_t>();
            r.skip(1);
            n.cell = r.read<int32_t>();
            n.x = r.read<int32_t>();
            n.y = r.read<int32_t>();
            n.links = r.read<std::array<uint16_t, 8>>();
            n.extra = r.read<uint8_t>();
            map.nodes[list].push_back(n);
        }
    }
    const int cells = map.columns * map.rows;
    for (int cell = 0; cell < cells;) {
        if (r.read<int32_t>() == 1) {
            const auto run = r.read<int32_t>();
            if (!r.ok() || run <= 0) return fail("map cell run is invalid");
            cell += std::min(run, cells - cell);
            continue;
        }
        IsoTile t;
        t.cell = cell++;
        t.id = r.read<int32_t>();
        t.word = r.read<uint16_t>();
        t.fields = r.read<std::array<int32_t, 5>>();
        t.bytes = r.read<std::array<uint8_t, 4>>();
        for (IsoLayer* layer : {&t.ground, &t.object}) {
            layer->sprite = r.read<int32_t>();
            if (has_names && layer->sprite >= 0) layer->name = fixed_text(r.take(50));
        }
        if (!r.ok()) return fail("map cells are truncated");
        map.tiles.push_back(std::move(t));
    }
    // An optional list of extra values follows; no shipped map has one.
    r.read<int32_t>();
    if (!r.ok()) return fail("map trailer is missing");
    return map;
}

std::optional<IsoStyle> parse_iso_style(Bytes file, std::string& error) {
    Reader r(file);
    IsoStyle out;
    out.background = fixed_text(r.take(30));
    for (;;) {
        const auto cell = r.read<int32_t>();
        if (!r.ok()) { error = "style list has no end marker"; return {}; }
        if (cell == -1) return out;
        out.cells.emplace_back(cell, r.read<int32_t>());
    }
}

std::optional<WaveInfo> parse_wave(Bytes file, std::string& error) {
    auto fail = [&](std::string_view what) { error = what; return std::nullopt; };
    Reader r(file);
    const auto riff = r.read<uint32_t>();
    r.skip(4);
    if (r.read<uint32_t>() != 0x45564157 || riff != 0x46464952) return fail("not a WAVE file");
    WaveInfo out;
    bool have_format = false, have_data = false;
    while (r.remaining() >= 8 && !(have_format && have_data)) {
        const auto id = r.read<uint32_t>(), size = r.read<uint32_t>();
        const Bytes body = r.take(size);
        if (!r.ok()) return fail("WAVE chunk is truncated");
        if (size & 1 && r.remaining()) r.skip(1);
        Reader chunk(body);
        if (id == 0x20746d66) { // "fmt "
            out.format = chunk.read<uint16_t>();
            out.channels = chunk.read<uint16_t>();
            out.rate = chunk.read<int32_t>();
            chunk.skip(4);
            out.block_align = chunk.read<uint16_t>();
            out.bits = chunk.read<uint16_t>();
            have_format = chunk.ok() && out.channels > 0 && out.rate > 0 && out.block_align > 0;
            if (!have_format) return fail("WAVE format is invalid");
        } else if (id == 0x74636166) { // "fact"
            out.samples = chunk.read<uint32_t>();
        } else if (id == 0x61746164) { // "data"
            out.data = body;
            have_data = true;
        }
    }
    if (!have_format || !have_data) return fail("WAVE file has no sound data");
    if (out.format == 1) out.samples = uint32_t(out.data.size() / size_t(out.block_align));
    return out;
}

std::optional<BinkInfo> parse_bink(Bytes file, std::string& error) {
    Reader r(file);
    const auto magic = r.read<uint32_t>(), size = r.read<uint32_t>();
    BinkInfo out;
    out.frames = r.read<uint32_t>();
    r.skip(8);
    out.width = r.read<int32_t>();
    out.height = r.read<int32_t>();
    out.rate = r.read<uint32_t>();
    out.rate_divisor = r.read<uint32_t>();
    r.skip(4);
    out.audio_tracks = r.read<uint32_t>();
    if (!r.ok() || (magic & 0xffffff) != 0x4b4942) { error = "not a Bink movie"; return {}; }
    if (uint64_t(size) + 8 > file.size()) { error = "Bink movie is truncated"; return {}; }
    return out;
}
} // namespace pc2::formats
