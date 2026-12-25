#pragma once
#include <string>
#include <string_view>
#include "installed.h"
#include "port/bind.h"
#include "port/sound.h"
#include "sim/sound.h"

// A sound output that only writes down what it is asked for, in the shape of the port and in that of the original.
// compare() puts it into both copies of the game, and compares what was written down.
namespace pc2::live {
using guest::addr, guest::Call, guest::ptr, guest::ref;
namespace sounds {
// Both sides write down here what they ask the sound output for. Answers depend only on the number they are asked about.
struct Recorder {
    Hash hash;
    std::string text;
    uint32_t next = 1000, seed = 0, calls = 0;
    void add(const char* what, uint32_t a = 0, uint32_t b = 0, const char* file = "") {
        for (const char* p : {what, file}) hash.add_bytes(p, std::strlen(p));
        hash.add(a); hash.add(b);
        ++calls;
        text += std::string(what) + ' ' + std::to_string(a) + ' ' + std::to_string(b) + ' ' + file + '\n';
    }
    uint32_t mixed(uint32_t v) const { return (v * 2654435761u ^ seed) >> 7; }
    uint32_t load(const char* file) { add("load", 0, 0, file); return mixed(next) % 16 ? next++ : (next++, 0); }
    uint32_t stream(const char* file) { add("stream", 0, 0, file); return next++; }
    bool plays(uint32_t v) const { return mixed(v) % 2; }
    uint32_t position(uint32_t v) const { return mixed(v) % 5'000'000; }
};
inline Recorder g_record;

struct Output final : sim::SoundOutput {
    bool open() override { g_record.add("open"); return true; }
    void close() override { g_record.add("close"); }
    uint32_t create_group() override { g_record.add("group"); return g_record.next++; }
    uint32_t load(const char* f) override { return g_record.load(f); }
    void unload(uint32_t s) override { if (s) g_record.add("unload", s); }
    void add_sound(uint32_t g, uint32_t s) override { if (s) g_record.add("add sound", g, s); }
    void set_volume(uint32_t s, uint32_t v) override { if (s) g_record.add("volume", s, v); }
    void restart(uint32_t s, bool r) override { if (s) g_record.add("restart", s, r); }
    void play_once_more(uint32_t s) override { if (s) g_record.add("once more", s); }
    void stop(uint32_t s) override { if (s) g_record.add("stop", s); }
    bool plays(uint32_t s) override { return s && g_record.plays(s); }
    uint32_t open_stream(const char* f) override { return g_record.stream(f); }
    void close_stream(uint32_t s) override { if (s) g_record.add("close stream", s); }
    void add_stream(uint32_t g, uint32_t s) override { if (s) g_record.add("add stream", g, s); }
    void set_stream_volume(uint32_t s, uint32_t v) override { if (s) g_record.add("stream volume", s, v); }
    void set_position(uint32_t s, uint32_t p) override { if (s) g_record.add("position", s, p); }
    uint32_t position(uint32_t s) override { return s ? g_record.position(s) : 0; }
    void fade_in(uint32_t s, float t) override { if (s) g_record.add("fade in", s, port::bits(t)); }
    void play(uint32_t s, bool r) override { if (s) g_record.add("play", s, r); }
    void play_and_close(uint32_t s) override { if (s) g_record.add("play and close", s); }
    bool stream_plays(uint32_t s) override { return s && g_record.plays(s); }
    void set_group_volume(uint32_t g, uint32_t v) override { if (g) g_record.add("group volume", g, v); }
    void stop_group(uint32_t g) override { if (g) g_record.add("stop group", g); }
};
struct Ports final : sim::SoundPorts {
    Output out;
    sim::SoundOutput& output() override { return out; }
    sim::SoundOptions& options() override { return port::sound_ports().options(); }
    const char* language() override { return port::sound_ports().language(); }
    uint32_t time_ms() override { return port::sound_ports().time_ms(); }
};
inline Ports g_ports;

// The same as an object with the original's interface for its sound library.
template <size_t N> void method(Call& c) { // (this, number, value)
    constexpr const char* kNames[] = {"unload", "close stream", "restart", "once more", "play", "play and close", "stop", "position", "volume", "stream volume", "fade in", "add sound", "add stream", "group volume", "stop group"};
    const bool has_value = std::string_view(kNames[N]) != "once more" && c.name[0] == '3';
    const bool adds = std::string_view(kNames[N]).starts_with("add ");
    if (c.args[1] && (!adds || c.args[2])) g_record.add(kNames[N], c.args[1], has_value ? c.args[2] : 0);
    c.r.eax = 0;
}
inline addr original_engine() {
    static const addr object = [] {
        const auto nothing = [](uint32_t arguments) { return guest::make_thunk("nothing", [](Call& c) { c.r.eax = 0; }, arguments * 4); };
        std::vector<addr> table(0x120 / 4, nothing(2));
        const auto set = [&](uint32_t at, guest::Handler h, uint32_t arguments) { table[at / 4] = guest::make_thunk(arguments >= 3 ? "3" : "2", h, arguments * 4); };
        set(0x00, [](Call&) {}, 1);
        set(0x04, [](Call& c) { g_record.add("close"); c.r.eax = 0; }, 1);
        set(0x08, [](Call& c) { ref<uint32_t>(c.args[1]) = 0; c.r.eax = 0; }, 2); // no DirectSound: films are silent
        set(0x28, [](Call& c) { const uint32_t s = ref<uint32_t>(c.args[2]) = g_record.load(ptr<char>(c.args[1])); c.r.eax = s ? 0 : 0x80004005; }, 3);
        set(0x34, [](Call& c) { ref<uint32_t>(c.args[3]) = g_record.stream(ptr<char>(c.args[1])); c.r.eax = 0; }, 4);
        set(0x38, [](Call& c) { g_record.add("group"); ref<uint32_t>(c.args[1]) = g_record.next++; c.r.eax = 0; }, 2);
        set(0x50, method<0>, 2); set(0x54, method<1>, 2); set(0x58, method<2>, 3); set(0x5c, method<3>, 3); set(0x60, method<4>, 3); set(0x64, method<5>, 2);
        set(0x68, method<6>, 2); set(0x78, method<7>, 3); set(0x7c, method<8>, 3); set(0x80, method<9>, 3); set(0x94, method<10>, 4); set(0x9c, method<11>, 3);
        set(0xa0, method<12>, 3); set(0xa4, method<13>, 3); set(0xa8, method<14>, 2);
        set(0xf0, [](Call& c) { ref<uint32_t>(c.args[2]) = c.args[1] ? g_record.position(c.args[1]) : 0; c.r.eax = 0; }, 3);
        const guest::Handler plays = [](Call& c) { if (c.args[1]) ref<uint8_t>(c.args[2]) = g_record.plays(c.args[1]); c.r.eax = 0; };
        set(0xf4, plays, 3); set(0xf8, plays, 3);
        const addr o = guest::alloc(16);
        ref<addr>(o) = guest::make_vtable(table);
        return o;
    }();
    return object;
}

} // namespace sounds
using sounds::g_ports, sounds::g_record, sounds::original_engine;
} // namespace pc2::live
