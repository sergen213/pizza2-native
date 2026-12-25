#include "audio/player.h"
#include <algorithm>
#include <cmath>
#include <vector>
#include "core/log.h"

namespace pc2::audio {
namespace {
void start(Voice& v, bool repeat) {
    v.looping = repeat;
    if (!v.playing) { v.ramp_left = v.gain * v.left; v.ramp_right = v.gain * v.right; } // at once, so that attacks stay sharp
    v.playing = true;
}
void stop_voice(Voice& v) { v.playing = false; v.position = 0; }
void prepare(Voice& v, const Wave& w, const std::vector<int16_t>& samples, Group group) {
    v.data = reinterpret_cast<const uint8_t*>(samples.data());
    v.bytes = uint32_t(samples.size() * 2);
    v.format = {w.rate(), w.channels(), 16};
    v.rate = w.rate();
    v.group = group;
}
} // namespace

float gain_of_volume(uint32_t volume) {
    if (!volume) return 0;
    const int hundredths = int(-2000 * std::log10(double(sim::kFullVolume) / volume));
    return std::pow(10.f, float(hundredths) / 2000.f);
}

// ---- short sounds ----------------------------------------------------------------------------------------
struct Player::Effect {
    Mixer& mixer;
    std::vector<int16_t> samples;
    Voice voice;
    std::vector<std::unique_ptr<Voice>> more;   // the same sound again, each as loud as the sound was when it was made
    uint32_t group = 0;

    Effect(Mixer& m, Wave& w) : mixer(m), samples(size_t(w.frames()) * size_t(w.channels())) {
        w.read(0, samples.data(), w.frames());
        prepare(voice, w, samples, Group::Effects);
        mixer.add(&voice);
    }
    ~Effect() { drop_more(); mixer.remove(&voice); }
    void drop_more() { for (auto& v : more) mixer.remove(v.get()); more.clear(); }
    // Starts the first of them that is silent, and forgets the silent ones between it and the next one that plays.
    bool reuse() {
        bool used = false;
        for (size_t i = 0; i < more.size();) {
            {
                const auto lock = mixer.lock();
                if (more[i]->playing) { if (used) return true; ++i; continue; }
                if (!used) { start(*more[i++], false); used = true; continue; }
            }
            drop(i);
        }
        return used;
    }
    void drop_silent() {
        for (size_t i = more.size(); i--;) {
            { const auto lock = mixer.lock(); if (more[i]->playing) continue; }
            drop(i);
        }
    }
    void drop(size_t i) { mixer.remove(more[i].get()); more.erase(more.begin() + ptrdiff_t(i)); }
};

Player::Effect* Player::effect(uint32_t number) { const auto it = effects_.find(number); return it == effects_.end() ? nullptr : it->second.get(); }

uint32_t Player::load(const char* file) { const std::lock_guard one(api_);
    std::string error;
    auto wave = Wave::open(find_(file), error);
    if (!wave || !wave->frames()) { log::debug(log::Cat::Audio, "{}: {}", file, error); return 0; }
    effects_[++last_number_] = std::make_unique<Effect>(mixer_, *wave);
    return last_number_;
}
void Player::unload(uint32_t sound) { const std::lock_guard one(api_); effects_.erase(sound); }
void Player::add_sound(uint32_t group, uint32_t sound) { const std::lock_guard one(api_); if (Effect* const e = effect(sound)) e->group = group; }
void Player::set_volume(uint32_t sound, uint32_t volume) { const std::lock_guard one(api_);
    Effect* const e = effect(sound);
    if (!e || volume > sim::kFullVolume) return;
    const float gain = gain_of_volume(volume);
    const auto lock = mixer_.lock();
    e->voice.gain = gain;
}
void Player::restart(uint32_t sound, bool repeat) { const std::lock_guard one(api_);
    Effect* const e = effect(sound);
    if (!e) return;
    e->drop_more();
    const auto lock = mixer_.lock();
    stop_voice(e->voice);
    start(e->voice, repeat);
}
void Player::play_once_more(uint32_t sound) { const std::lock_guard one(api_);
    Effect* const e = effect(sound);
    if (!e) return;
    if (!plays(sound)) {
        e->drop_silent();
        const auto lock = mixer_.lock();
        start(e->voice, false);
        return;
    }
    if (e->reuse()) return;
    auto v = std::make_unique<Voice>();
    v->data = e->voice.data; v->bytes = e->voice.bytes; v->format = e->voice.format; v->rate = e->voice.rate; v->group = e->voice.group;
    v->gain = e->voice.gain;
    start(*v, false);
    mixer_.add(v.get());
    e->more.push_back(std::move(v));
}
void Player::stop(uint32_t sound) { const std::lock_guard one(api_);
    Effect* const e = effect(sound);
    if (!e) return;
    e->drop_more();
    const auto lock = mixer_.lock();
    stop_voice(e->voice);
}
bool Player::plays(uint32_t sound) { const std::lock_guard one(api_);
    Effect* const e = effect(sound);
    const auto lock = mixer_.lock();
    return e && e->voice.playing;
}

// ---- streams -------------------------------------------------------------------------------------------------
// The memory holds one second. While one half plays, the other one is filled. The original does the same, and three
// things depend on it: position() is that of the filling, a stream only ends together with a half, and always after one that
// was silent or shorter than a half.
class Player::Stream {
public:
    Voice voice;
    uint32_t group = 0;
    bool closes_itself = false;

    Stream(std::vector<formats::Bytes> files) : files_(std::move(files)) {
        if (!open_file(0)) return;
        exists_ = true;
        const size_t channels = size_t(wave_->channels());
        half_ = uint32_t(wave_->rate()) / 2;
        memory_.resize(size_t(wave_->rate()) * channels);
        prepare(voice, *wave_, memory_, channels == 2 ? Group::Music : Group::Effects);
    }
    bool exists() const { return exists_; }
    bool started() const { return started_; }
    bool ended() const { return ended_; }

    void set_volume(uint32_t v) {
        if (v > sim::kFullVolume) return;
        volume_ = v;
        voice.gain = gain_of_volume(v);
    }
    void set_position(uint32_t frame) { position_ = frame; seek_ = true; }
    uint32_t position() const { return started_ ? position_ : 0; }
    // A hundred steps for the whole scale, so a quiet stream needs fewer of them, but the same time.
    void fade_in(float seconds) {
        if (!volume_) return;
        const uint32_t steps = volume_ / 100;
        const uint32_t step_ms = steps ? uint32_t(seconds * 1000) / steps : 1;
        fade_step_ = std::max(1u, step_ms) * uint32_t(Mixer::kRate) / 1000;
        faded_ = 0;
        voice.gain = 0;
    }
    void play(bool repeat) {
        if (!exists_ || voice.playing) return;
        repeat_ = repeat;
        started_ = true;
        ended_ = last_part_ = silent_part_ = false;
        voice.position = 0;
        fill(0, half_);
        next_ = 1;
        start(voice, true);
    }
    void stop() {
        stop_voice(voice);
        started_ = false;
        set_position(0);
        if (closes_itself) ended_ = true;
    }
    void before_block(int frames) {
        if (fade_step_) {
            faded_ += uint32_t(frames);
            const uint64_t reached = faded_ * 100 / fade_step_;
            voice.gain = gain_of_volume(uint32_t(std::min<uint64_t>(reached, volume_)));
            if (reached >= volume_) fade_step_ = 0;
        }
        if (voice.playing && (voice.position >= half_) != (next_ == 1)) fill_next();
    }
private:
    bool open_file(size_t n) {
        std::string error;
        file_ = n;
        wave_ = n < files_.size() ? Wave::open(files_[n], error) : std::nullopt;
        at_ = 0;
        return wave_.has_value();
    }
    int16_t* place(uint32_t frame) { return memory_.data() + size_t(frame) * size_t(voice.format.channels); }
    void silence(uint32_t from, uint32_t frames) { std::fill(place(from), place(from + frames), int16_t(0)); }
    void fill(uint32_t to, uint32_t frames) {
        if (seek_) { if (position_ > wave_->frames()) position_ = 0; at_ = position_; seek_ = false; }
        position_ += frames;
        while (frames) {
            const uint32_t n = wave_->read(at_, place(to), frames);
            at_ += n; to += n; frames -= n;
            if (!frames) break;
            if (!repeat_ || !wave_->frames()) { silence(to, frames); break; }
            at_ = 0;
        }
    }
    void fill_next() {
        uint32_t to = next_ * half_, frames = half_;
        next_ ^= 1;
        if (last_part_) {
            if (silent_part_) { stop_voice(voice); ended_ = true; return; }
            silent_part_ = true;
            silence(to, frames);
            return;
        }
        if (const uint32_t rest = wave_->frames() - std::min(at_, wave_->frames()); rest < frames) { // the file ends
            if (rest) fill(to, rest);
            to += rest; frames -= rest;
            const bool more = file_ + 1 < files_.size() ? open_file(file_ + 1) : repeat_ && (!file_ || open_file(0));
            if (!more) { silence(to, frames); last_part_ = true; return; }
            set_position(0);
        }
        fill(to, frames);
    }

    std::vector<formats::Bytes> files_;
    size_t file_ = 0;
    std::optional<Wave> wave_;
    std::vector<int16_t> memory_;
    uint32_t half_ = 0;                         // frames
    uint32_t at_ = 0;                           // in the file
    uint32_t position_ = 0;
    uint32_t next_ = 0;                         // half to fill
    bool exists_ = false, seek_ = false, repeat_ = false, started_ = false, last_part_ = false, silent_part_ = false, ended_ = false;
    uint32_t volume_ = sim::kFullVolume;
    uint64_t faded_ = 0;                        // output frames since the beginning
    uint32_t fade_step_ = 0;                    // output frames for 100 units of volume; 0: no fade
};

Player::Player(Mixer& m, Find f) : mixer_(m), find_(std::move(f)) { mixer_.add(this); }
Player::~Player() { close(); mixer_.remove(this); }
void Player::close() { const std::lock_guard one(api_);
    decltype(streams_) old;
    { const auto lock = mixer_.lock(); old.swap(streams_); }
    for (auto& [number, s] : old) mixer_.remove(&s->voice);
    effects_.clear();
}
uint32_t Player::create_group() { const std::lock_guard one(api_); return ++last_number_; }

void Player::before_block(int frames) { for (auto& [number, s] : streams_) s->before_block(frames); }
void Player::drop_ended() {
    std::vector<std::unique_ptr<Stream>> old;
    {
        const auto lock = mixer_.lock();
        std::erase_if(streams_, [&](auto& s) { return s.second->closes_itself && (s.second->ended() || !s.second->exists()) && (old.push_back(std::move(s.second)), true); });
    }
    for (auto& s : old) mixer_.remove(&s->voice);
}
Player::Stream* Player::stream(uint32_t number) {
    const auto it = streams_.find(number);
    return it == streams_.end() || it->second->closes_itself ? nullptr : it->second.get();
}

uint32_t Player::open_stream(const char* names) { const std::lock_guard one(api_);
    drop_ended();
    std::vector<formats::Bytes> files;
    for (std::string_view rest = names; !rest.empty();) {
        const size_t comma = std::min(rest.find(','), rest.size());
        const formats::Bytes file = find_(rest.substr(0, comma));
        if (file.empty()) log::debug(log::Cat::Audio, "{} is missing", rest.substr(0, comma));
        files.push_back(file);
        rest.remove_prefix(std::min(comma + 1, rest.size()));
    }
    auto s = std::make_unique<Stream>(std::move(files));
    Voice* const voice = &s->voice;
    {
        const auto lock = mixer_.lock();
        streams_[++last_number_] = std::move(s);
    }
    mixer_.add(voice);
    return last_number_;
}
void Player::close_stream(uint32_t number) { const std::lock_guard one(api_);
    std::unique_ptr<Stream> old;
    {
        const auto lock = mixer_.lock();
        if (!stream(number)) return;
        old = std::move(streams_[number]);
        streams_.erase(number);
    }
    mixer_.remove(&old->voice);
}
void Player::add_stream(uint32_t group, uint32_t number) { const std::lock_guard one(api_); const auto lock = mixer_.lock(); if (Stream* const s = stream(number)) s->group = group; }
void Player::set_stream_volume(uint32_t number, uint32_t volume) { const std::lock_guard one(api_); const auto lock = mixer_.lock(); if (Stream* const s = stream(number)) s->set_volume(volume); }
void Player::set_position(uint32_t number, uint32_t sample) { const std::lock_guard one(api_); const auto lock = mixer_.lock(); if (Stream* const s = stream(number)) s->set_position(sample); }
uint32_t Player::position(uint32_t number) { const std::lock_guard one(api_); const auto lock = mixer_.lock(); Stream* const s = stream(number); return s ? s->position() : 0; }
void Player::fade_in(uint32_t number, float seconds) { const std::lock_guard one(api_); const auto lock = mixer_.lock(); if (Stream* const s = stream(number)) s->fade_in(seconds); }
void Player::play(uint32_t number, bool repeat) { const std::lock_guard one(api_); const auto lock = mixer_.lock(); if (Stream* const s = stream(number)) s->play(repeat); }
void Player::play_and_close(uint32_t number) { const std::lock_guard one(api_);
    const auto lock = mixer_.lock();
    Stream* const s = stream(number);
    if (!s) return;
    s->play(false);
    s->closes_itself = true;
}
bool Player::stream_plays(uint32_t number) { const std::lock_guard one(api_); const auto lock = mixer_.lock(); Stream* const s = stream(number); return s && s->voice.playing; }

void Player::set_group_volume(uint32_t group, uint32_t volume) { const std::lock_guard one(api_);
    for (auto& [number, e] : effects_) if (e->group == group) set_volume(number, volume);
    const auto lock = mixer_.lock();
    for (auto& [number, s] : streams_) if (s->group == group) s->set_volume(volume);
}
void Player::stop_group(uint32_t group) { const std::lock_guard one(api_);
    for (auto& [number, e] : effects_) if (e->group == group) stop(number);
    const auto lock = mixer_.lock();
    for (auto& [number, s] : streams_) if (s->group == group) s->stop();
}
} // namespace pc2::audio
