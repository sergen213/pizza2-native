// Animation files: a header, the sequences, the sizes and places of the frames, their pixels, and the palette of 8-bit files.
#include <algorithm>
#include <cstring>
#include "sim/animation.h"
#include "sim/archive_file.h"
#include "sim/drawing_ports.h"
#include "sim/host.h"
#include "sim/palette.h"
#include "sim/surface.h"

namespace pc2::sim {
namespace {
constexpr uint32_t kVersionMark = 0xca420000;           // of files with a version number, in its lower half
constexpr uint32_t kNumberBytes = 20;                   // from sequence_count() to the unused number behind version()
constexpr uint32_t kImageBytes = 28;                    // Image from flags() to key()
}
bool AnimationSet::create(Surface& display, Archives& all, const char* name, bool late) {
    loads_late() = 0;
    loaded() = 1;
    file() = nullptr;
    palette() = nullptr;
    speed() = 1;
    frame_widths() = nullptr;
    frames() = nullptr;
    sequences() = nullptr;
    animations() = nullptr;
    ArchiveFile f(all, name);
    if (!f) return false;
    f.read(&sequence_count(), kNumberBytes);
    f.read(&flags(), kImageBytes);
    // Files from before version 1 have other sequences and one more byte for every frame, version 2 has 32-bit sizes.
    const uint32_t number = version() & 0xffff, version = (this->version() & 0xffff0000) == kVersionMark && number <= 2 ? number : 0;
    sequences() = static_cast<Sequence*>(host().allocate(uint32_t(sequence_count()) * sizeof(Sequence)));
    if (version == 0) {
        for (int32_t i = 0; i < sequence_count(); ++i) convert_sequence(f.get<OldSequence>(), sequences()[i]);
    } else f.read(sequences().get(), uint32_t(sequence_count()) * sizeof(Sequence));

    const auto count = uint32_t(frame_count());
    const uint32_t bytes = f.get<uint32_t>() - sizeof(uint32_t); // of the rest of the file
    const uint32_t head_bytes = count * (4 * sizeof(uint16_t) + (version < 2 ? sizeof(uint16_t) : sizeof(uint32_t)) + (version == 0 ? 1 : 0));
    if (late) {
        frames_size() = bytes - head_bytes - (is_wide() ? 0 : Palette::kFileBytes);
        container() = address_of(&all);
        loads_late() = 1;
        loaded() = 0;
        file() = static_cast<char*>(host().allocate(uint32_t(std::strlen(name)) + 1));
        std::strcpy(file().get(), name);
    }
    const uint32_t present = late ? head_bytes : bytes;
    auto* at = static_cast<uint8_t*>(host().allocate(present));
    f.read(at, present);
    if (late) frames_offset() = f.position();
    const auto take = [&](uint32_t size) { uint8_t* const part = at; at += size; return part; };
    frame_widths() = reinterpret_cast<int16_t*>(take(count * 2));
    frame_heights() = reinterpret_cast<int16_t*>(take(count * 2));
    frame_lefts() = reinterpret_cast<uint16_t*>(take(count * 2));
    frame_tops() = reinterpret_cast<uint16_t*>(take(count * 2));
    has_own_sizes() = version < 2;
    if (version < 2) {
        const auto* const sizes = reinterpret_cast<const uint16_t*>(take(count * 2));
        frame_bytes() = static_cast<uint32_t*>(host().allocate(count * sizeof(uint32_t)));
        std::copy_n(sizes, count, frame_bytes().get());
    } else frame_bytes() = reinterpret_cast<uint32_t*>(take(count * 4));
    if (version == 0) take(count);
    frames() = static_cast<Ptr<uint8_t>*>(host().allocate(count * uint32_t(sizeof frames()[0])));
    for (uint32_t i = 0; i < count; ++i) frames()[i] = late || !frame_bytes()[i] ? nullptr : take(frame_bytes()[i]);

    const bool six_bits = display.six_green_bits() && !(flags() & kCoverage);
    if (is_wide()) {
        colours() = nullptr;
        if (loaded() && six_bits) convert_frames();     // frames that are loaded later stay as they are. No file of the game has 16 bits
    } else {
        uint8_t file_palette[Palette::kFileBytes];
        if (late) {
            f.seek(frames_offset() + frames_size());
            f.read(file_palette, sizeof file_palette);
        }
        palette() = new_palette(six_bits, late ? file_palette : at, false);
        colours() = palette()->colours;
    }
    capacity() = 0;
    animations() = nullptr;
    bounds_left() = kUnknown;
    return true;
}
void AnimationSet::convert_frames() {
    for (int32_t i = 0; i < frame_count(); ++i) {
        auto* const pixels = reinterpret_cast<uint16_t*>(frames()[i].get());
        for (uint32_t k = 0; k < frame_bytes()[i] / 2; ++k) {
            if (pixels[k] == key()) ++k;                // a run and its length
            else convert_from_555(pixels + k, 1);
        }
    }
}
void AnimationSet::destroy() {
    if (has_own_sizes()) {
        host().release(frame_bytes().get());
        frame_bytes() = nullptr;
    }
    host().release(sequences().get());
    host().release(animations().get());
    // The block of all frames begins with the first one. When that has no picture, the block stays behind, as in the original.
    if (loads_late() && loaded()) host().release(frames()[0].get());
    host().release(file().get());
    host().release(frames().get());
    host().release(frame_widths().get());               // and all that was read with it
    delete_palette(palette().get());
}
AnimationSet* new_animations(Surface& display, Archives& archives, const char* file) {
    auto* const set = static_cast<AnimationSet*>(host().allocate(AnimationSet::kBytes));
    set->vtable() = host().vtable(Class::AnimationSet);
    set->create(display, archives, file, true);
    return set;
}
AnimationSet* load_animations(Surface& display, Archives& archives, const char* file) {
    auto* const set = static_cast<AnimationSet*>(host().allocate(AnimationSet::kBytes));
    set->vtable() = host().vtable(Class::AnimationSet);
    if (set->create(display, archives, file, false)) return set;
    delete_animations(set);
    return nullptr;
}
void delete_animations(AnimationSet* set) {
    if (!set) return;
    drawing_ports().destroy(*set);
    host().release(set);
}
} // namespace pc2::sim
