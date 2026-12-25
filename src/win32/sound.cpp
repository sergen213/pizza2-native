// The sound device.
#include "audio/mixer.h"
#include "win32/internal.h"
#include <mutex>

namespace pc2::win32 {
namespace {
audio::Mixer g_mixer;
}
audio::Mixer& mixer() {
    static std::once_flag once;
    std::call_once(once, [] {
        std::string error;
        g_mixer.set_volumes(g_options.master_volume, g_options.music_volume, g_options.effects_volume);
        // Without a device the game keeps running silently; positions stop, which only stalls streams.
        if (!g_mixer.open(g_options.audio_device, error)) log::error(Cat::Audio, "no audio output: {}", error);
    });
    return g_mixer;
}
void shutdown_audio() { g_mixer.close(); }
void set_volumes(int master, int music, int effects) { g_mixer.set_volumes(master, music, effects); }
void set_audio_paused(bool p) { g_mixer.set_paused(p); }
} // namespace pc2::win32
