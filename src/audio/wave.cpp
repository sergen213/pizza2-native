#include "audio/wave.h"
#include <algorithm>
#include "formats/data.h"

namespace pc2::audio {
namespace {
constexpr int kPcm = 1, kImaAdpcm = 0x11;
constexpr int16_t kSteps[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279,
    307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428,
    4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
constexpr int8_t kIndexSteps[8] = {-1, -1, -1, -1, 2, 4, 6, 8};

struct Decoder {
    int value, index;
    int16_t next(int code) {
        const int step = kSteps[index];
        int change = step >> 3;
        if (code & 4) change += step;
        if (code & 2) change += step >> 1;
        if (code & 1) change += step >> 2;
        value = std::clamp(code & 8 ? value - change : value + change, -32768, 32767);
        index = std::clamp(index + kIndexSteps[code & 7], 0, 88);
        return int16_t(value);
    }
};
} // namespace

std::optional<Wave> Wave::open(formats::Bytes file, std::string& error) {
    const auto info = formats::parse_wave(file, error);
    if (!info) return {};
    Wave w;
    w.data_ = info->data;
    w.rate_ = info->rate;
    w.channels_ = info->channels;
    const uint32_t header = 4 * uint32_t(info->channels);
    if (info->channels > 2 || !((info->format == kPcm && info->bits == 16) || (info->format == kImaAdpcm && info->bits == 4 && uint32_t(info->block_align) > header))) {
        error = "unsupported sound format";
        return {};
    }
    w.frames_ = info->samples;
    if (info->format == kImaAdpcm) {
        w.block_bytes_ = uint32_t(info->block_align);
        w.block_frames_ = (w.block_bytes_ - header) * 2 / uint32_t(w.channels_) + 1;
        w.frames_ = std::min(w.frames_, uint32_t(w.data_.size() / w.block_bytes_) * w.block_frames_);
        w.block_.resize(size_t(w.block_frames_) * size_t(w.channels_));
    }
    return w;
}

// A block begins with a sample for each channel. Then groups of eight samples of 4 bits follow, channel after channel.
void Wave::decode_block(uint32_t block) {
    const uint8_t* from = data_.data() + size_t(block) * block_bytes_;
    const uint32_t channels = uint32_t(channels_);
    Decoder d[2];
    for (uint32_t c = 0; c < channels; ++c, from += 4) {
        d[c] = {int16_t(from[0] | from[1] << 8), std::min<int>(from[2], 88)};
        block_[c] = int16_t(d[c].value);
    }
    for (uint32_t frame = 1; frame + 8 <= block_frames_; frame += 8)
        for (uint32_t c = 0; c < channels; ++c)
            for (uint32_t i = 0; i < 8; i += 2, ++from) {
                block_[(frame + i) * channels + c] = d[c].next(*from & 15);
                block_[(frame + i + 1) * channels + c] = d[c].next(*from >> 4);
            }
    decoded_ = block;
}
uint32_t Wave::read(uint32_t from, int16_t* to, uint32_t frames) {
    if (from >= frames_) return 0;
    frames = std::min(frames, frames_ - from);
    const uint32_t channels = uint32_t(channels_);
    if (!block_bytes_) {
        std::memcpy(to, data_.data() + size_t(from) * channels * 2, size_t(frames) * channels * 2);
        return frames;
    }
    for (uint32_t left = frames; left;) {
        const uint32_t block = from / block_frames_, inside = from % block_frames_, n = std::min(left, block_frames_ - inside);
        if (decoded_ != block) decode_block(block);
        std::memcpy(to, block_.data() + size_t(inside) * channels, size_t(n) * channels * 2);
        from += n; to += size_t(n) * channels; left -= n;
    }
    return frames;
}
} // namespace pc2::audio
