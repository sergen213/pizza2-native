#include "formats/animation.h"

namespace pc2::formats {
namespace {
constexpr size_t kSequenceSize = 0x98;

// Versions 1 and 2 hold 16 segments; the older record, converted by 0x533310, holds six in another layout.
AnimationSequence read_sequence(Bytes record, bool old_layout) {
    AnimationSequence s;
    Reader r(record);
    if (old_layout) s.name = fixed_text(r.take(16));
    bool ended = false;
    for (int i = 0; i < (old_layout ? 6 : 16); ++i) {
        AnimationSegment g;
        if (old_layout) {
            g.first = int16_t(r.read<int32_t>());
            g.last = int16_t(r.read<int32_t>());
            g.ping_pong = r.read<int32_t>() == 1;
            g.repeats = int8_t(r.read<int32_t>());
        } else {
            g.first = r.read<int16_t>();
            g.last = r.read<int16_t>();
            g.repeats = r.read<int8_t>();
            g.ping_pong = r.read<int8_t>() != 0;
        }
        ended |= g.first == -1;
        if (!ended) s.segments.push_back(g);
    }
    s.step_x = r.read<double>();
    s.step_y = r.read<double>();
    if (old_layout) {
        const double rate = r.read<double>() * 1000.0; // stored as frames per millisecond
        s.fps = rate >= 0 && rate < 256 ? int(rate) : 0;
    } else {
        r.skip(16);
        s.name = fixed_text(r.take(16));
        s.fps = r.read<uint8_t>();
    }
    return s;
}
} // namespace

std::optional<Animation> parse_animation(Bytes file, std::string& error) {
    auto fail = [&](std::string_view what) { error = what; return std::nullopt; };
    Reader r(file);
    Animation out;
    const auto sequence_count = r.read<uint32_t>(), frame_count = r.read<uint32_t>();
    r.skip(4);
    const auto tag = r.read<uint32_t>();
    r.skip(4);
    if ((tag >> 16) == 0xca42 && ((tag & 0xffff) == 1 || (tag & 0xffff) == 2)) out.version = int(tag & 0xffff);
    out.info = read_sprite_info(r);
    if (!r.ok()) return fail("animation header is truncated");
    if (out.info.bpp != 8 && out.info.bpp != 16) return fail("unknown animation pixel depth");
    if (sequence_count > r.remaining() / kSequenceSize) return fail("animation sequence table is truncated");
    out.sequences.reserve(sequence_count);
    for (uint32_t i = 0; i < sequence_count; ++i) out.sequences.push_back(read_sequence(r.take(kSequenceSize), out.version == 0));

    const auto block_size = r.read<uint32_t>(); // counts itself
    if (!r.ok() || block_size < 4 || block_size - 4 > r.remaining()) return fail("animation frame block is truncated");
    Reader block(r.take(block_size - 4));
    const size_t size_bytes = out.version == 2 ? 4 : 2;
    if (frame_count > block.remaining() / (8 + size_bytes)) return fail("animation frame table is truncated");
    out.frames.resize(frame_count);
    for (auto& f : out.frames) f.width = block.read<int16_t>() / (out.info.bpp > 8 ? 2 : 1);
    for (auto& f : out.frames) f.height = block.read<int16_t>();
    for (auto& f : out.frames) f.x = block.read<int16_t>();
    for (auto& f : out.frames) f.y = block.read<int16_t>();
    Reader sizes(block.take(frame_count * size_bytes));
    if (out.version == 0) block.skip(frame_count); // one unidentified byte per frame, skipped by the engine too
    for (auto& f : out.frames) {
        if (f.width < 0 || f.height < 0) return fail("animation frame has negative dimensions");
        f.data = block.take(size_bytes == 4 ? sizes.read<uint32_t>() : sizes.read<uint16_t>());
        if (f.data.empty()) f.width = f.height = 0;
    }
    if (out.info.bpp == 8) out.colors.bgr = block.take(768);
    if (!block.ok() || !sizes.ok()) return fail("animation frames are truncated");
    return out;
}
} // namespace pc2::formats
