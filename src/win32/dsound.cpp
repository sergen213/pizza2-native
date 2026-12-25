// DirectSound 1 with software 3D buffers, on top of the SDL3 mixer.
#include "audio/mixer.h"
#include "win32/internal.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <mutex>
#include <set>

namespace pc2::win32 {
namespace {
using audio::Mixer;
using audio::Voice;
constexpr uint32_t DS_OK = 0, DSERR_INVALIDPARAM = 0x80070057, DSERR_NOINTERFACE = 0x80004002, DSERR_CONTROLUNAVAIL = 0x8878001e;
enum : uint32_t { CTRL3D = 0x10, CTRLFREQUENCY = 0x20, CTRLPAN = 0x40, CTRLVOLUME = 0x80, PRIMARY = 1, STATIC_ = 2 };

Mixer g_mixer;
std::once_flag g_open_once;

struct WaveFormat { uint16_t tag, channels; uint32_t rate, bytes_per_second; uint16_t align, bits; };
struct BufferDesc { uint32_t size, flags, bytes, reserved; addr format; };
struct Vec { float x = 0, y = 0, z = 0; };
struct Params3D { uint32_t size = 64; Vec position, velocity; uint32_t inside = 360, outside = 360; Vec cone{0, 0, 1}; int32_t cone_volume = 0; float min = 1, max = 1e9f; uint32_t mode = 0; };
static_assert(sizeof(Params3D) == 64);
struct Listener { uint32_t size = 64; Vec position, velocity, front{0, 0, 1}, top{0, 1, 0}; float distance = 1, rolloff = 1, doppler = 1; };
static_assert(sizeof(Listener) == 64);

struct Memory { addr data; uint32_t bytes; int users; };       // shared by duplicated buffers
struct Buffer {
    uint32_t flags = 0;
    Memory* memory = nullptr;
    WaveFormat format{1, 2, 22050, 88200, 4, 16};
    int32_t volume = 0, pan = 0;
    Voice voice;
    Params3D p3d;
    addr object = 0, object3d = 0;
};
std::mutex g_mutex;                                             // 3D state and the buffer set
std::set<Buffer*> g_buffers3d;
Listener g_listener;
addr g_ds_vt = 0, g_buffer_vt = 0, g_b3d_vt = 0, g_listener_vt = 0;

float attenuation(int32_t hundredths_db) { return hundredths_db <= -10000 ? 0.f : std::pow(10.f, float(std::min(hundredths_db, 0)) / 2000.f); }

void apply(Buffer& b) { // g_mutex held
    float gain = attenuation(b.volume);
    float left = b.pan > 0 ? attenuation(-b.pan) : 1.f, right = b.pan < 0 ? attenuation(b.pan) : 1.f;
    if (b.flags & CTRL3D && b.p3d.mode != 2) {
        const Vec& l = g_listener.position;
        const Vec d = b.p3d.mode == 1 ? b.p3d.position : Vec{b.p3d.position.x - l.x, b.p3d.position.y - l.y, b.p3d.position.z - l.z};
        const float dist = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z) * g_listener.distance;
        const float lo = b.p3d.min * g_listener.distance, hi = b.p3d.max * g_listener.distance;
        if (dist > lo && lo > 0) gain *= lo / (lo + g_listener.rolloff * (std::min(dist, hi) - lo));
        // right = top x front in DirectSound's left-handed system
        const Vec& f = g_listener.front; const Vec& t = g_listener.top;
        const Vec r{t.y * f.z - t.z * f.y, t.z * f.x - t.x * f.z, t.x * f.y - t.y * f.x};
        const float len = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
        const float side = len > 1e-6f ? std::clamp((d.x * r.x + d.y * r.y + d.z * r.z) / len, -1.f, 1.f) : 0.f;
        const float angle = (side + 1) * float(M_PI) / 4; // equal power, unity in the centre
        left = std::min(1.f, std::cos(angle) * float(M_SQRT2)); right = std::min(1.f, std::sin(angle) * float(M_SQRT2));
    }
    auto l = g_mixer.lock();
    b.voice.gain = gain; b.voice.left = left; b.voice.right = right;
}
void apply_locked(Buffer& b) { std::lock_guard l(g_mutex); apply(b); }

Buffer& buffer(ComObject* o) { return *reinterpret_cast<Buffer*>(o->host); }
uint32_t add_ref(ComObject* o) { return uint32_t(__atomic_add_fetch(&o->refs, 1, __ATOMIC_ACQ_REL)); }
uint32_t drop_ref(ComObject* o) { return uint32_t(__atomic_sub_fetch(&o->refs, 1, __ATOMIC_ACQ_REL)); }

// ---- buffers ------------------------------------------------------------------------------------------
uint32_t b_Release(ComObject* o) {
    if (const uint32_t n = drop_ref(o)) return n;
    Buffer* b = &buffer(o);
    g_mixer.remove(&b->voice);
    {
        std::lock_guard l(g_mutex);
        g_buffers3d.erase(b);
        if (b->memory && !--b->memory->users) { guest::free(b->memory->data); delete b->memory; }
    }
    if (b->object3d) guest::free(b->object3d);
    delete b;
    guest::free(to_guest(o));
    return 0;
}
uint32_t b3_AddRef(ComObject* o) { return add_ref(ptr<ComObject>(buffer(o).object)); }
uint32_t b3_Release(ComObject* o) { return b_Release(ptr<ComObject>(buffer(o).object)); }
uint32_t b_Query(ComObject* o, const uint32_t* iid, addr* out) {
    Buffer& b = buffer(o);
    *out = 0;
    if (iid[0] == 0x279afa86 && b.flags & CTRL3D) {
        std::lock_guard l(g_mutex);
        if (!b.object3d) b.object3d = make_com_object(g_b3d_vt, &b);
        *out = b.object3d;
    } else if (iid[0] == 0x279afa84 && b.flags & PRIMARY) { *out = make_com_object(g_listener_vt, nullptr); return DS_OK; }
    else if (iid[0] == 0x279afa85 || iid[0] == 0) *out = b.object;
    else return DSERR_NOINTERFACE;            // property sets (EAX) are not available
    add_ref(ptr<ComObject>(b.object));
    return DS_OK;
}
uint32_t b_GetCaps(ComObject* o, uint32_t* c) { const Buffer& b = buffer(o); c[1] = b.flags | 8; c[2] = b.memory ? b.memory->bytes : 0; c[3] = c[4] = 0; return DS_OK; }
uint32_t b_GetCurrentPosition(ComObject* o, uint32_t* play, uint32_t* write) {
    Buffer& b = buffer(o);
    if (b.flags & PRIMARY) { if (play) *play = 0; if (write) *write = 0; return DS_OK; }
    auto l = g_mixer.lock();
    const uint32_t align = b.format.align, bytes = b.voice.bytes;
    const uint32_t at = uint32_t(b.voice.position) * align % std::max(bytes, 1u);
    if (play) *play = at;
    if (write) *write = b.voice.playing ? (at + uint32_t(b.format.rate / 66) * align) % std::max(bytes, 1u) : at; // 15 ms ahead, like the emulated driver
    return DS_OK;
}
uint32_t b_GetFormat(ComObject* o, uint8_t* out, uint32_t n, uint32_t* written) {
    uint8_t ex[18]{}; std::memcpy(ex, &buffer(o).format, 16);
    if (out) std::memcpy(out, ex, std::min(n, 18u));
    if (written) *written = out ? std::min(n, 18u) : 18;
    return DS_OK;
}
uint32_t b_GetVolume(ComObject* o, int32_t* v) { *v = buffer(o).volume; return DS_OK; }
uint32_t b_GetPan(ComObject* o, int32_t* v) { *v = buffer(o).pan; return DS_OK; }
uint32_t b_GetFrequency(ComObject* o, uint32_t* v) { *v = uint32_t(buffer(o).voice.rate); return DS_OK; }
uint32_t b_GetStatus(ComObject* o, uint32_t* s) { auto l = g_mixer.lock(); const Voice& v = buffer(o).voice; *s = v.playing ? v.looping ? 5 : 1 : 0; return DS_OK; }
uint32_t b_Initialize(ComObject*, uint32_t, uint32_t) { return DS_OK; }
uint32_t b_Lock(ComObject* o, uint32_t offset, uint32_t bytes, addr* p1, uint32_t* n1, addr* p2, uint32_t* n2, uint32_t flags) {
    Buffer& b = buffer(o);
    if (!b.memory) return 0x88780032; // DSERR_PRIOLEVELNEEDED: no write access to the primary buffer
    const uint32_t size = b.memory->bytes;
    if (flags & 1) b_GetCurrentPosition(o, nullptr, &offset); // FROMWRITECURSOR
    if (flags & 2) bytes = size;                              // ENTIREBUFFER
    if (offset >= size || bytes > size) return DSERR_INVALIDPARAM;
    const uint32_t first = std::min(bytes, size - offset);
    *p1 = b.memory->data + offset; *n1 = first;
    if (p2) *p2 = bytes > first ? b.memory->data : 0;
    if (n2) *n2 = bytes - first;
    return DS_OK;
}
uint32_t b_Unlock(ComObject*, uint32_t, uint32_t, uint32_t, uint32_t) { return DS_OK; }
uint32_t b_Play(ComObject* o, uint32_t, uint32_t, uint32_t flags) {
    Buffer& b = buffer(o);
    if (b.flags & PRIMARY) return DS_OK;
    auto l = g_mixer.lock();
    b.voice.looping = flags & 1;
    if (!b.voice.playing) { // start at full level instead of ramping, so attacks stay sharp
        const float g = b.voice.gain;
        b.voice.ramp_left = g * b.voice.left; b.voice.ramp_right = g * b.voice.right;
    }
    b.voice.playing = true;
    return DS_OK;
}
uint32_t b_SetCurrentPosition(ComObject* o, uint32_t at) { Buffer& b = buffer(o); auto l = g_mixer.lock(); if (b.voice.bytes) b.voice.position = at % b.voice.bytes / b.format.align; return DS_OK; }
uint32_t b_SetFormat(ComObject* o, const WaveFormat* f) { Buffer& b = buffer(o); if (b.flags & PRIMARY) b.format = *f; return b.flags & PRIMARY ? DS_OK : 0x88780032; }
uint32_t b_SetVolume(ComObject* o, int32_t v) { Buffer& b = buffer(o); if (!(b.flags & CTRLVOLUME) && !(b.flags & PRIMARY)) return DSERR_CONTROLUNAVAIL; b.volume = std::clamp(v, -10000, 0); apply_locked(b); return DS_OK; }
uint32_t b_SetPan(ComObject* o, int32_t v) { Buffer& b = buffer(o); if (!(b.flags & CTRLPAN)) return DSERR_CONTROLUNAVAIL; b.pan = std::clamp(v, -10000, 10000); apply_locked(b); return DS_OK; }
uint32_t b_SetFrequency(ComObject* o, uint32_t hz) {
    Buffer& b = buffer(o);
    if (!(b.flags & CTRLFREQUENCY)) return DSERR_CONTROLUNAVAIL;
    auto l = g_mixer.lock();
    b.voice.rate = hz ? int(std::clamp(hz, 100u, 100000u)) : int(b.format.rate);
    return DS_OK;
}
uint32_t b_Stop(ComObject* o) { auto l = g_mixer.lock(); buffer(o).voice.playing = false; return DS_OK; }
uint32_t b_Restore(ComObject*) { return DS_OK; }

// ---- 3D -------------------------------------------------------------------------------------------------
#define GET3D(name, T, field) uint32_t b3_Get##name(ComObject* o, T* v) { *v = buffer(o).p3d.field; return DS_OK; }
#define SET3D(name, T, field) uint32_t b3_Set##name(ComObject* o, T v, uint32_t) { std::lock_guard l(g_mutex); Buffer& b = buffer(o); b.p3d.field = v; apply(b); return DS_OK; }
#define SET3V(name, field) uint32_t b3_Set##name(ComObject* o, float x, float y, float z, uint32_t) { std::lock_guard l(g_mutex); Buffer& b = buffer(o); b.p3d.field = {x, y, z}; apply(b); return DS_OK; }
GET3D(ConeOrientation, Vec, cone) GET3D(ConeOutsideVolume, int32_t, cone_volume) GET3D(MaxDistance, float, max) GET3D(MinDistance, float, min) GET3D(Mode, uint32_t, mode) GET3D(Position, Vec, position) GET3D(Velocity, Vec, velocity)
SET3D(ConeOutsideVolume, int32_t, cone_volume) SET3D(MaxDistance, float, max) SET3D(MinDistance, float, min) SET3D(Mode, uint32_t, mode)
SET3V(ConeOrientation, cone) SET3V(Position, position) SET3V(Velocity, velocity)
uint32_t b3_GetAll(ComObject* o, Params3D* p) { *p = buffer(o).p3d; return DS_OK; }
uint32_t b3_SetAll(ComObject* o, const Params3D* p, uint32_t) { std::lock_guard l(g_mutex); Buffer& b = buffer(o); b.p3d = *p; apply(b); return DS_OK; }
uint32_t b3_GetConeAngles(ComObject* o, uint32_t* i, uint32_t* e) { *i = buffer(o).p3d.inside; *e = buffer(o).p3d.outside; return DS_OK; }
uint32_t b3_SetConeAngles(ComObject* o, uint32_t i, uint32_t e, uint32_t) { buffer(o).p3d.inside = i; buffer(o).p3d.outside = e; return DS_OK; }

void listener_changed() { for (Buffer* b : g_buffers3d) apply(*b); }
#define GETL(name, T, field) uint32_t l_Get##name(ComObject*, T* v) { *v = g_listener.field; return DS_OK; }
#define SETL(name, field) uint32_t l_Set##name(ComObject*, float v, uint32_t) { std::lock_guard l(g_mutex); g_listener.field = v; listener_changed(); return DS_OK; }
#define SETLV(name, field) uint32_t l_Set##name(ComObject*, float x, float y, float z, uint32_t) { std::lock_guard l(g_mutex); g_listener.field = {x, y, z}; listener_changed(); return DS_OK; }
GETL(DistanceFactor, float, distance) GETL(DopplerFactor, float, doppler) GETL(Position, Vec, position) GETL(RolloffFactor, float, rolloff) GETL(Velocity, Vec, velocity)
SETL(DistanceFactor, distance) SETL(DopplerFactor, doppler) SETL(RolloffFactor, rolloff) SETLV(Position, position) SETLV(Velocity, velocity)
uint32_t l_Release(ComObject* o) { const uint32_t n = drop_ref(o); if (!n) guest::free(to_guest(o)); return n; }
uint32_t l_GetAll(ComObject*, Listener* p) { *p = g_listener; return DS_OK; }
uint32_t l_SetAll(ComObject*, const Listener* p, uint32_t) { std::lock_guard l(g_mutex); g_listener = *p; listener_changed(); return DS_OK; }
uint32_t l_GetOrientation(ComObject*, Vec* f, Vec* t) { *f = g_listener.front; *t = g_listener.top; return DS_OK; }
uint32_t l_SetOrientation(ComObject*, float a, float b, float c, float d, float e, float f, uint32_t) { std::lock_guard l(g_mutex); g_listener.front = {a, b, c}; g_listener.top = {d, e, f}; listener_changed(); return DS_OK; }
uint32_t l_Commit(ComObject*) { return DS_OK; }

// ---- device ------------------------------------------------------------------------------------------------
addr new_buffer(uint32_t flags, Memory* memory, const WaveFormat& f) {
    auto* b = new Buffer;
    b->flags = flags; b->memory = memory; b->format = f;
    if (memory) {
        Voice& v = b->voice;
        v.data = ptr<uint8_t>(memory->data); v.bytes = memory->bytes;
        v.format = {int(f.rate), f.channels, f.bits}; v.rate = int(f.rate);
        // Effects are static buffers. Streams, i.e. music and speech, are stereo without DSBCAPS_STATIC.
        v.group = !(flags & STATIC_) && f.channels == 2 ? audio::Group::Music : audio::Group::Effects;
        g_mixer.add(&v);
    }
    b->object = make_com_object(g_buffer_vt, b);
    { std::lock_guard l(g_mutex); if (flags & CTRL3D && memory) g_buffers3d.insert(b); apply(*b); }
    return b->object;
}
uint32_t d_CreateSoundBuffer(ComObject*, const BufferDesc* d, addr* out, uint32_t) {
    *out = 0;
    if (d->flags & PRIMARY) { *out = new_buffer(d->flags, nullptr, WaveFormat{1, 2, 22050, 88200, 4, 16}); return DS_OK; }
    if (!d->format || !d->bytes) return DSERR_INVALIDPARAM;
    const WaveFormat f = ref<WaveFormat>(d->format);
    if (f.tag != 1 || (f.bits != 8 && f.bits != 16) || f.channels < 1 || f.channels > 2) { log::warn(Cat::Audio, "unsupported sample format tag {} {} bit {} channels", f.tag, f.bits, f.channels); return 0x88780064; }
    const addr data = alloc(d->bytes + 64);
    if (!data) return 0x8007000e;
    if (f.bits == 8) std::memset(ptr(data), 0x80, d->bytes);
    log::debug(Cat::Audio, "sound buffer {} bytes, {} Hz, {} bit, {} channels, flags {:#x}", d->bytes, f.rate, f.bits, f.channels, d->flags);
    *out = new_buffer(d->flags, new Memory{data, d->bytes, 1}, f);
    return DS_OK;
}
uint32_t d_GetCaps(ComObject*, uint32_t* c) {
    const uint32_t size = c[0];
    std::memset(c + 1, 0, size - 4);
    c[1] = 0x20 | 0xf5f; // emulated driver, all primary and secondary formats
    c[2] = 100; c[3] = 100000; c[4] = 1;
    return DS_OK;
}
uint32_t d_Duplicate(ComObject*, ComObject* from, addr* out) {
    Buffer& b = buffer(from);
    if (!b.memory) { *out = 0; return DSERR_INVALIDPARAM; }
    { std::lock_guard l(g_mutex); ++b.memory->users; }
    *out = new_buffer(b.flags, b.memory, b.format);
    Buffer& n = buffer(ptr<ComObject>(*out));
    n.volume = b.volume; n.pan = b.pan; n.voice.rate = b.voice.rate;
    apply_locked(n);
    return DS_OK;
}
uint32_t d_Query(ComObject*, const uint32_t*, addr* out) { *out = 0; return DSERR_NOINTERFACE; }
uint32_t d_Release(ComObject* o) { const uint32_t n = drop_ref(o); if (!n) guest::free(to_guest(o)); return n; }
uint32_t d_SetCooperativeLevel(ComObject*, uint32_t, uint32_t) { return DS_OK; }
uint32_t d_Compact(ComObject*) { return DS_OK; }
uint32_t d_GetSpeakerConfig(ComObject*, uint32_t* v) { *v = 4; return DS_OK; }
uint32_t d_SetSpeakerConfig(ComObject*, uint32_t) { return DS_OK; }
uint32_t d_Initialize(ComObject*, uint32_t) { return DS_OK; }
} // namespace

Mixer& mixer() {
    static std::once_flag once;
    std::call_once(once, [] {
        std::string error;
        g_mixer.set_volumes(g_options.master_volume, g_options.music_volume, g_options.effects_volume);
        // Without a device the game keeps running silently; positions stop, which only stalls streams.
        if (!g_mixer.open(g_options.audio_device, error)) log::error(Cat::Audio, "no audio output: {}", error);
    });
    return g_mixer;
}
addr create_direct_sound() {
    mixer();
    std::call_once(g_open_once, [] {
#define M(fn) stdcall_thunk<fn>(#fn)
        g_ds_vt = make_vtable(std::array{M(d_Query), M(add_ref), M(d_Release), M(d_CreateSoundBuffer), M(d_GetCaps), M(d_Duplicate), M(d_SetCooperativeLevel), M(d_Compact), M(d_GetSpeakerConfig), M(d_SetSpeakerConfig), M(d_Initialize)});
        g_buffer_vt = make_vtable(std::array{M(b_Query), M(add_ref), M(b_Release), M(b_GetCaps), M(b_GetCurrentPosition), M(b_GetFormat), M(b_GetVolume), M(b_GetPan), M(b_GetFrequency), M(b_GetStatus), M(b_Initialize),
            M(b_Lock), M(b_Play), M(b_SetCurrentPosition), M(b_SetFormat), M(b_SetVolume), M(b_SetPan), M(b_SetFrequency), M(b_Stop), M(b_Unlock), M(b_Restore)});
        g_b3d_vt = make_vtable(std::array{M(b_Query), M(b3_AddRef), M(b3_Release), M(b3_GetAll), M(b3_GetConeAngles), M(b3_GetConeOrientation), M(b3_GetConeOutsideVolume), M(b3_GetMaxDistance), M(b3_GetMinDistance), M(b3_GetMode),
            M(b3_GetPosition), M(b3_GetVelocity), M(b3_SetAll), M(b3_SetConeAngles), M(b3_SetConeOrientation), M(b3_SetConeOutsideVolume), M(b3_SetMaxDistance), M(b3_SetMinDistance), M(b3_SetMode), M(b3_SetPosition), M(b3_SetVelocity)});
        g_listener_vt = make_vtable(std::array{M(d_Query), M(add_ref), M(l_Release), M(l_GetAll), M(l_GetDistanceFactor), M(l_GetDopplerFactor), M(l_GetOrientation), M(l_GetPosition), M(l_GetRolloffFactor), M(l_GetVelocity),
            M(l_SetAll), M(l_SetDistanceFactor), M(l_SetDopplerFactor), M(l_SetOrientation), M(l_SetPosition), M(l_SetRolloffFactor), M(l_SetVelocity), M(l_Commit)});
#undef M
    });
    return make_com_object(g_ds_vt, nullptr);
}
void shutdown_audio() { g_mixer.close(); }
void set_volumes(int master, int music, int effects) { g_mixer.set_volumes(master, music, effects); }
void set_audio_paused(bool p) { g_mixer.set_paused(p); }
} // namespace pc2::win32
