#include "audio/mixer.h"
#include "core/log.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>

namespace pc2::audio {
Mixer::~Mixer() { close(); }

bool Mixer::open(const std::string& name, std::string& error) {
    available_ = false;
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) { error = SDL_GetError(); return false; }
    SDL_AudioDeviceID id = SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK; // follows the default device when it changes
    if (!name.empty()) {
        int n = 0;
        SDL_AudioDeviceID* ids = SDL_GetAudioPlaybackDevices(&n);
        for (int i = 0; i < n; ++i) if (const char* s = SDL_GetAudioDeviceName(ids[i]); s && name == s) id = ids[i];
        SDL_free(ids);
        if (id == SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK) log::warn(log::Cat::Audio, "device '{}' not found, using the default", name);
    }
    const SDL_AudioSpec spec{SDL_AUDIO_F32, 2, kRate};
    stream_ = SDL_OpenAudioDeviceStream(id, &spec, &Mixer::feed, this);
    if (!stream_ && id != SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK) {
        id = SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK;
        stream_ = SDL_OpenAudioDeviceStream(id, &spec, &Mixer::feed, this);
    }
    if (!stream_ || (!paused_ && !SDL_ResumeAudioStreamDevice(stream_))) {
        error = SDL_GetError();
        if (stream_) SDL_DestroyAudioStream(stream_);
        stream_ = nullptr;
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return false;
    }
    device_ = id == SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK ? 0 : id;
    available_ = true;
    SDL_AddEventWatch(&Mixer::device_event, this);
    log::info(log::Cat::Audio, "playing through {} ({})", SDL_GetCurrentAudioDriver(), name.empty() ? "default device" : name);
    return true;
}
bool Mixer::device_event(void* self, SDL_Event* e) {
    auto& m = *static_cast<Mixer*>(self);
    if (e->type != SDL_EVENT_AUDIO_DEVICE_REMOVED || e->adevice.recording) return true;
    std::lock_guard l(m.device_mutex_);
    if (!m.device_ || e->adevice.which != m.device_) return true;
    m.device_ = 0;
    const SDL_AudioSpec spec{SDL_AUDIO_F32, 2, kRate};
    SDL_AudioStream* next = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, &Mixer::feed, self);
    if (next) {
        SDL_DestroyAudioStream(m.stream_); // waits for a running callback, so the two never mix at once
        m.stream_ = next;
    }
    m.available_ = next && (m.paused_ || SDL_ResumeAudioStreamDevice(next));
    if (!m.available_) { log::warn(log::Cat::Audio, "the sound device is gone and there is no other: {}", SDL_GetError()); return true; }
    log::info(log::Cat::Audio, "the sound device is gone, playing through the default device");
    return true;
}
void Mixer::close() {
    if (!stream_) return;
    SDL_RemoveEventWatch(&Mixer::device_event, this);
    SDL_DestroyAudioStream(stream_);
    stream_ = nullptr;
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}
void Mixer::set_volumes(int master, int music, int effects) {
    std::lock_guard l(mutex_);
    volumes_[int(Group::Music)] = float(master * music) / 10000.f;
    volumes_[int(Group::Effects)] = float(master * effects) / 10000.f;
}
void Mixer::set_paused(bool p) {
    std::lock_guard l(device_mutex_);
    paused_ = p;
    if (!stream_ || !available_) return;
    if (p) SDL_PauseAudioStreamDevice(stream_);
    else if (!SDL_ResumeAudioStreamDevice(stream_)) {
        available_ = false;
        log::warn(log::Cat::Audio, "cannot resume audio output: {}", SDL_GetError());
    }
}
void Mixer::add(BlockListener* b) { std::lock_guard l(mutex_); listeners_.push_back(b); }
void Mixer::remove(BlockListener* b) { std::lock_guard l(mutex_); std::erase(listeners_, b); }
void Mixer::add(Voice* v) { std::lock_guard l(mutex_); voices_.push_back(v); }
void Mixer::remove(Voice* v) { std::lock_guard l(mutex_); std::erase(voices_, v); }

void Mixer::feed(void* self, SDL_AudioStream* stream, int additional, int) {
    auto& m = *static_cast<Mixer*>(self);
    for (int frames = additional / 8; frames > 0;) {
        const int n = std::min(frames, 480);
        m.block_.resize(size_t(n) * 2);
        m.mix(m.block_.data(), n);
        SDL_PutAudioStreamData(stream, m.block_.data(), n * 8);
        frames -= n;
    }
}

void Mixer::mix(float* out, int frames) {
    std::fill(out, out + frames * 2, 0.f);
    std::lock_guard l(mutex_);
    mixed_ += uint64_t(frames);
    for (BlockListener* const b : listeners_) b->before_block(frames);
    for (Voice* v : voices_) {
        if (!v->playing) continue;
        const float level = volumes_[int(v->group)];
        const float volume = v->gain * level;
        const float tl = volume * v->left, tr = volume * v->right;
        if (v->first_block) {
            v->ramp_left *= level;
            v->ramp_right *= level;
            v->first_block = false;
        }
        const int frame_bytes = v->format.channels * v->format.bits / 8;
        const uint32_t total = v->bytes / uint32_t(frame_bytes);
        if (!total) continue;
        const double step = double(v->rate) / kRate;
        const auto sample = [&](int64_t i, int c) -> float {
            if (i < 0 || i >= int64_t(total)) { if (!v->looping) return 0; i = (i % total + total) % total; }
            const uint8_t* p = v->data + size_t(i) * size_t(frame_bytes) + (v->format.channels == 2 ? c * v->format.bits / 8 : 0);
            if (v->format.bits == 8) return float(int(*p) - 128) / 128.f;
            return float(int16_t(p[0] | p[1] << 8)) / 32768.f;
        };
        const float dl = (tl - v->ramp_left) / float(frames), dr = (tr - v->ramp_right) / float(frames);
        float gl = v->ramp_left, gr = v->ramp_right;
        for (int f = 0; f < frames; ++f) {
            const int64_t i = int64_t(v->position);
            const float t = float(v->position - double(i));
            float s[2] = {};
            for (int c = 0; c < v->format.channels; ++c) { // 4-point Hermite
                const float a = sample(i - 1, c), b = sample(i, c), d = sample(i + 1, c), e = sample(i + 2, c);
                const float c1 = 0.5f * (d - a), c2 = a - 2.5f * b + 2 * d - 0.5f * e, c3 = 0.5f * (e - a) + 1.5f * (b - d);
                s[c] = ((c3 * t + c2) * t + c1) * t + b;
            }
            if (v->format.channels == 1) s[1] = s[0];
            gl += dl; gr += dr;
            out[f * 2] += s[0] * gl;
            out[f * 2 + 1] += s[1] * gr;
            v->position += step;
            if (v->position >= total) {
                if (v->looping) v->position = std::fmod(v->position, double(total));
                else { v->playing = false; v->position = 0; break; }
            }
        }
        v->ramp_left = tl; v->ramp_right = tr;
    }
    for (int i = 0; i < frames * 2; ++i) out[i] = std::clamp(out[i], -1.f, 1.f);
}
} // namespace pc2::audio
