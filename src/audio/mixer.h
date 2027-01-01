#pragma once
// Mixes looping or one-shot PCM voices whose sample memory belongs to the caller and may be rewritten while playing,
// which is what DirectSound streaming buffers need.
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

struct SDL_AudioStream;
union SDL_Event;

namespace pc2::audio {
struct Format { int rate = 22050, channels = 1, bits = 16; };
enum class Group { Effects, Music };

struct Voice {
    // Set before add(), or through the Mixer's setters afterwards.
    const uint8_t* data = nullptr;
    uint32_t bytes = 0;
    Format format;
    Group group = Group::Effects;

    bool playing = false, looping = false, first_block = false;
    double position = 0;            // frames
    int rate = 22050;
    float gain = 1, left = 1, right = 1;
    float ramp_left = 0, ramp_right = 0; // gains reached at the end of the previous block, to avoid clicks

    void start(bool repeat) {
        playing = first_block = true;
        looping = repeat;
        // Keep the attack, including the starting point of a fade. The mixer applies the user's level at playback.
        ramp_left = gain * left;
        ramp_right = gain * right;
    }
};

// Prepares its voices before they are mixed.
class BlockListener {
public:
    virtual void before_block(int frames) = 0;                     // with the lock of the mixer; must be quick
protected:
    ~BlockListener() = default;
};

class Mixer {
public:
    ~Mixer();
    bool open(const std::string& device_name, std::string& error); // empty = system default
    bool available() const { return available_; }
    void close();
    void set_volumes(int master, int music, int effects);          // percent
    void set_paused(bool);

    void add(Voice*);
    void remove(Voice*);                                           // afterwards the voice is never touched again
    void add(BlockListener*);
    void remove(BlockListener*);
    std::unique_lock<std::mutex> lock() { return std::unique_lock(mutex_); }
    void mix(float* stereo, int frames);                           // for tests and the device callback
    int output_rate() const { return kRate; }
    uint64_t mixed_frames() const { return mixed_; }
    static constexpr int kRate = 48000;
private:
    static void feed(void*, SDL_AudioStream*, int additional, int total);
    std::mutex mutex_;
    std::vector<Voice*> voices_;
    std::vector<BlockListener*> listeners_;
    std::vector<float> block_;
    static bool device_event(void* self, SDL_Event*); // a chosen device that disappears is replaced by the default one
    std::mutex device_mutex_;                         // stream_ and device_; never taken by the audio callback
    SDL_AudioStream* stream_ = nullptr;
    uint32_t device_ = 0;                             // chosen physical device; 0 = SDL follows the default itself
    bool paused_ = false;
    std::atomic<bool> available_{true};              // manual mixing works without opening a device; a failed device does not
    float volumes_[2] = {1, 1};
    uint64_t mixed_ = 0;
};
} // namespace pc2::audio
