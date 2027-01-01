#pragma once
// Plays the game's sound files through the mixer: short sounds from memory, music and speech as streams.
#include <functional>
#include <memory>
#include <mutex>
#include <unordered_map>
#include "audio/mixer.h"
#include "audio/wave.h"
#include "sim/sound.h"

namespace pc2::audio {
// Loudness of a volume from 0 to sim::kFullVolume. In whole hundredths of a decibel, as DirectSound takes it.
float gain_of_volume(uint32_t volume);

class Player final : public sim::SoundOutput, BlockListener {
public:
    // find returns a file of the sound archive, empty when it is missing. Its memory stays valid.
    using Find = std::function<formats::Bytes(std::string_view name)>;
    Player(Mixer&, Find);
    ~Player();

    bool open() override { return mixer_.available(); }
    void close() override;
    uint32_t create_group() override;

    uint32_t load(const char* file) override;
    void unload(uint32_t sound) override;
    void add_sound(uint32_t group, uint32_t sound) override;
    void set_volume(uint32_t sound, uint32_t volume) override;
    void restart(uint32_t sound, bool repeat) override;
    void play_once_more(uint32_t sound) override;
    void stop(uint32_t sound) override;
    bool plays(uint32_t sound) override;

    uint32_t open_stream(const char* files) override;
    void close_stream(uint32_t stream) override;
    void add_stream(uint32_t group, uint32_t stream) override;
    void set_stream_volume(uint32_t stream, uint32_t volume) override;
    void set_position(uint32_t stream, uint32_t sample) override;
    uint32_t position(uint32_t stream) override;
    void fade_in(uint32_t stream, float seconds) override;
    void play(uint32_t stream, bool repeat) override;
    void play_and_close(uint32_t stream) override;
    bool stream_plays(uint32_t stream) override;

    void set_group_volume(uint32_t group, uint32_t volume) override;
    void stop_group(uint32_t group) override;
private:
    struct Effect;
    class Stream;
    Effect* effect(uint32_t);
    Stream* stream(uint32_t);
    void before_block(int frames) override;
    void drop_ended();

    std::recursive_mutex api_;                  // several threads of the game play sounds. Taken before the lock of the mixer
    Mixer& mixer_;
    Find find_;
    uint32_t last_number_ = 0;                  // of everything that has one
    std::unordered_map<uint32_t, std::unique_ptr<Effect>> effects_;
    std::unordered_map<uint32_t, std::unique_ptr<Stream>> streams_;
};
} // namespace pc2::audio
