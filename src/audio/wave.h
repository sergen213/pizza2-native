#pragma once
// The game's sound files: PCM or IMA ADPCM, one or two channels.
#include <optional>
#include <string>
#include <vector>
#include "formats/reader.h"

namespace pc2::audio {
class Wave {
public:
    static std::optional<Wave> open(formats::Bytes file, std::string& error);   // refers to file

    int rate() const { return rate_; }
    int channels() const { return channels_; }
    uint32_t frames() const { return frames_; }
    // Decodes frames from `from` on into 16-bit samples, channels next to each other. Returns how many there were.
    uint32_t read(uint32_t from, int16_t* to, uint32_t frames);
private:
    void decode_block(uint32_t block);
    formats::Bytes data_;
    int rate_ = 0, channels_ = 0;
    uint32_t frames_ = 0;
    uint32_t block_bytes_ = 0, block_frames_ = 0;   // of IMA ADPCM; 0: PCM
    static constexpr uint32_t kNone = ~0u;
    uint32_t decoded_ = kNone;                      // the block in block_
    std::vector<int16_t> block_;
};
} // namespace pc2::audio
