#pragma once
// Plays a film: which picture is due when, and its sound.
#include <chrono>
#include "audio/mixer.h"
#include "video/decoder.h"

namespace pc2::video {
// Sound that is delivered little by little and tells the time. When the program does not deliver in time, sound and time wait.
class FilmSound final : public audio::BlockListener {
public:
    FilmSound(audio::Mixer&, int rate, int channels);
    ~FilmSound();
    void start(double at_second);                           // of the film; forgets everything that was added
    // What follows. Up to the second `complete` nothing else will come: where sound is missing, there is silence.
    void add(std::vector<int16_t>&&, double complete);
    bool running() const;                                   // false: there is no sound device
    double second() const;                                  // what is heard now
private:
    void before_block(int frames) override;
    audio::Mixer& mixer_;
    audio::Voice voice_;
    std::vector<int16_t> ring_;                             // the mixer plays it round and round
    std::vector<int16_t> waiting_;
    uint64_t taken_ = 0;                                    // frame of the film with which waiting_ begins
    uint64_t complete_ = 0;
    uint64_t at_ = 0, filled_ = 0;                          // frames of the voice since the start: played, and prepared
    uint64_t pauses_ = 0;                                   // of these without sound because it was late
    uint64_t start_ = 0;
    std::chrono::steady_clock::time_point last_block_;
};

class Film {
public:
    static std::unique_ptr<Film> open(int file, uint64_t offset, audio::Mixer*, std::string& error); // see Decoder. No mixer: silent
    const FilmFormat& format() const { return decoder_->format(); }
    int number() const { return number_; }                  // of the picture that comes next, from 1

    bool early();                                           // too early for the next picture
    void decode();                                          // the next picture
    void copy(uint16_t* to, int row_pixels, bool six_bits_of_green, int scale) const { decoder_->copy(to, row_pixels, six_bits_of_green, scale); }
    void advance();                                         // to the next picture; after the last one follows the first
    void restart();                                         // from the first picture, and from here on with sound
private:
    void read_picture();
    using Clock = std::chrono::steady_clock;
    Clock::duration period() const { return std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double>(1 / format().fps)); }
    std::unique_ptr<Decoder> decoder_;
    std::unique_ptr<FilmSound> sound_;
    int number_ = 1;
    int decoded_ = 0;                                       // the last picture, 0: none yet
    bool sound_runs_ = false;
    bool ready_ = false;                                    // the next picture is decoded already
    Clock::time_point due_{};                               // of the next picture
};
} // namespace pc2::video
