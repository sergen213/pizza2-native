#include "video/film.h"
#include <algorithm>

namespace pc2::video {
namespace {
// The original player is a little ahead with the sound, probably because of the delay of sound cards.
constexpr double kSoundLead = 0.0307;
constexpr uint64_t kRingFrames = 8192;
constexpr double kDeviceGone = 0.25;                        // seconds without a call of the mixer
double seconds(std::chrono::steady_clock::duration d) { return std::chrono::duration<double>(d).count(); }
} // namespace

// ---- sound ---------------------------------------------------------------------------------------------------
FilmSound::FilmSound(audio::Mixer& m, int rate, int channels) : mixer_(m), ring_(kRingFrames * size_t(channels)) {
    voice_.data = reinterpret_cast<const uint8_t*>(ring_.data());
    voice_.bytes = uint32_t(ring_.size() * 2);
    voice_.format = {rate, channels, 16};
    voice_.rate = rate;
    voice_.group = channels == 2 ? audio::Group::Music : audio::Group::Effects;
    voice_.looping = true;
    mixer_.add(&voice_);
    mixer_.add(this);
}
FilmSound::~FilmSound() { mixer_.remove(this); mixer_.remove(&voice_); }

void FilmSound::start(double at_second) {
    const auto lock = mixer_.lock();
    waiting_.clear();
    taken_ = complete_ = at_ = filled_ = pauses_ = 0;
    start_ = uint64_t(at_second * voice_.rate);
    voice_.position = 0;
    voice_.ramp_left = voice_.ramp_right = 1;
    voice_.playing = true;
    last_block_ = {};
}
void FilmSound::add(std::vector<int16_t>&& more, double complete) {
    const auto lock = mixer_.lock();
    waiting_.insert(waiting_.end(), more.begin(), more.end());
    complete_ = uint64_t(complete * voice_.rate);
    if (taken_ < start_) {
        const size_t skipped = std::min(size_t(start_ - taken_) * size_t(voice_.format.channels), waiting_.size());
        waiting_.erase(waiting_.begin(), waiting_.begin() + ptrdiff_t(skipped));
        taken_ += skipped / size_t(voice_.format.channels);
    }
}
bool FilmSound::running() const {
    const auto lock = mixer_.lock();
    return last_block_ != std::chrono::steady_clock::time_point{} && seconds(std::chrono::steady_clock::now() - last_block_) < kDeviceGone;
}
double FilmSound::second() const {
    const auto lock = mixer_.lock();
    return double(start_ + at_ - std::min(pauses_, at_)) / voice_.rate + seconds(std::chrono::steady_clock::now() - last_block_);
}
void FilmSound::before_block(int frames) {
    if (!voice_.playing) return;
    const size_t channels = size_t(voice_.format.channels);
    at_ += (uint64_t(voice_.position) + kRingFrames - at_ % kRingFrames) % kRingFrames;
    last_block_ = std::chrono::steady_clock::now();
    const uint64_t wanted = at_ + uint64_t(frames) * uint64_t(voice_.rate) / audio::Mixer::kRate + 8; // the mixer looks a little ahead
    size_t used = 0;
    for (; filled_ < wanted; ++filled_) {
        int16_t* const to = ring_.data() + filled_ % kRingFrames * channels;
        if (used < waiting_.size()) {
            std::copy_n(waiting_.data() + used, channels, to);
            used += channels;
            ++taken_;
            continue;
        }
        std::fill_n(to, channels, int16_t(0));
        if (taken_ < complete_) ++taken_; else ++pauses_;
    }
    waiting_.erase(waiting_.begin(), waiting_.begin() + ptrdiff_t(used));
}

// ---- film -----------------------------------------------------------------------------------------------------
std::unique_ptr<Film> Film::open(int file, uint64_t offset, audio::Mixer* mixer, std::string& error) {
    auto decoder = Decoder::open(file, offset, error);
    if (!decoder) return nullptr;
    auto f = std::make_unique<Film>();
    f->decoder_ = std::move(decoder);
    if (mixer && f->format().sound_rate && f->format().sound_channels <= 2) f->sound_ = std::make_unique<FilmSound>(*mixer, f->format().sound_rate, f->format().sound_channels);
    return f;
}

bool Film::early() {
    // While there is sound, it is the clock.
    if (sound_ && sound_runs_ && sound_->running()) return sound_->second() - kSoundLead < (std::max(number_, 2) - 1) / format().fps;
    return Clock::now() < due_;
}
void Film::decode() {
    const auto now = Clock::now();
    if (!decoded_) due_ = now;
    const bool again = decoded_ == number_;                 // the first picture, when the film starts to play after it was opened
    if (!again) {
        if (now - due_ > period()) due_ = now + period();   // too late: the film goes on from here, one picture is shown for longer
        due_ += period();
    }
    if (!ready_) read_picture();
    ready_ = false;
    decoded_ = number_;
}
void Film::read_picture() {
    if (!decoder_->next()) { decoder_->rewind(); decoder_->next(); }
    if (sound_ && sound_runs_) sound_->add(decoder_->take_sound(), number_ / format().fps);
}
void Film::advance() {
    if (++number_ > format().frames) restart();
}
void Film::restart() {
    if (decoded_ == 1) due_ = Clock::now() + period();
    number_ = 1;
    decoder_->rewind();
    if (sound_) { sound_->start(kSoundLead); sound_runs_ = true; }
    read_picture();
    ready_ = true;
}
} // namespace pc2::video
