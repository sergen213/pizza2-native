#include "compare.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <map>
#include "../formats/builder.h"
#include "audio/player.h"
#include "core/paths.h"
#include "formats/archive.h"
#include "port/bind.h"
#include "win32/internal.h"

using namespace pc2;
using namespace pc2::live;
namespace {
using guest::addr, guest::ptr, guest::ref, guest::thiscall, guest::call;
constexpr addr kSound = 0x57ba0c;
constexpr ms kStart{60};
constexpr int kBlock = 480;                                     // frames, 10 ms

// The original's sound library, playing through the native DirectSound.
struct Original final : sim::SoundOutput {
    const addr object = ref<addr>(ref<addr>(kSound) + 8), text = guest::alloc(600), result = guest::alloc(8);
    uint32_t run(uint32_t method, std::initializer_list<uint32_t> args) {
        std::vector<uint32_t> all{object};
        all.insert(all.end(), args);
        const addr f = ref<addr>(ref<addr>(object) + method);
        switch (all.size()) {
        case 2: return call(f, {all[0], all[1]});
        case 3: return call(f, {all[0], all[1], all[2]});
        case 4: return call(f, {all[0], all[1], all[2], all[3]});
        default: std::abort();
        }
    }
    uint32_t name(const char* s) { std::strcpy(ptr<char>(text), s); ref<uint32_t>(result) = 0; return text; }
    bool open() override { return true; }
    void close() override {}
    uint32_t create_group() override { run(0x38, {result}); return ref<uint32_t>(result); }
    uint32_t load(const char* f) override { run(0x28, {name(f), result}); return ref<uint32_t>(result); }
    void unload(uint32_t s) override { run(0x50, {s}); }
    void add_sound(uint32_t g, uint32_t s) override { run(0x9c, {g, s}); }
    void set_volume(uint32_t s, uint32_t v) override { run(0x7c, {s, v}); }
    void restart(uint32_t s, bool r) override { run(0x58, {s, r}); }
    void play_once_more(uint32_t s) override { run(0x5c, {s, 0}); }
    void stop(uint32_t s) override { run(0x68, {s}); }
    bool plays(uint32_t s) override { run(0xf4, {s, result}); return ref<uint8_t>(result); }
    uint32_t open_stream(const char* f) override { run(0x34, {name(f), 1, result}); return ref<uint32_t>(result); }
    void close_stream(uint32_t s) override { run(0x54, {s}); }
    void add_stream(uint32_t g, uint32_t s) override { run(0xa0, {g, s}); }
    void set_stream_volume(uint32_t s, uint32_t v) override { run(0x80, {s, v}); }
    void set_position(uint32_t s, uint32_t p) override { run(0x78, {s, p}); }
    uint32_t position(uint32_t s) override { run(0xf0, {s, result}); return ref<uint32_t>(result); }
    void fade_in(uint32_t s, float t) override { run(0x94, {s, port::bits(t), 1}); }
    void play(uint32_t s, bool r) override { run(0x60, {s, r}); }
    void play_and_close(uint32_t s) override { run(0x64, {s}); }
    bool stream_plays(uint32_t s) override { run(0xf8, {s, result}); return ref<uint8_t>(result); }
    void set_group_volume(uint32_t g, uint32_t v) override { run(0xa4, {g, v}); }
    void stop_group(uint32_t g) override { run(0xa8, {g}); }
};

// Something happens at a time in ms; answers go into log.
using Log = std::vector<std::string>;
struct Step { int ms; std::function<void(sim::SoundOutput&, std::map<std::string, uint32_t>&, Log&)> run; };
struct Script { const char* name; int length; std::vector<Step> steps; bool fades = false; };
#define AT(ms) Step{ms, [](sim::SoundOutput& o [[maybe_unused]], std::map<std::string, uint32_t>& n [[maybe_unused]], Log& log [[maybe_unused]]) {
#define END }}
const Script kScripts[] = {
    {"effects", 3500, {
        AT(0) for (const char* f : {"sfx\\Sfx_Makepizza_Cut_Food.wav", "sfx\\Sfx_Action_Bomb_Explo.wav", "sfx\\Sfx_City_Zeppelin_Loop.wav", "sfx\\Sfx_Action_Gun_Shoot.wav", "sfx\\nothing.wav"}) n[f + 4] = o.load(f);
            log.push_back(n["nothing.wav"] ? "there" : "missing");
            o.set_volume(n["Sfx_Makepizza_Cut_Food.wav"], 10'000); o.restart(n["Sfx_Makepizza_Cut_Food.wav"], false); END,
        AT(200) o.set_volume(n["Sfx_Action_Bomb_Explo.wav"], 3'333); o.play_once_more(n["Sfx_Action_Bomb_Explo.wav"]); END,
        AT(350) o.play_once_more(n["Sfx_Action_Bomb_Explo.wav"]); o.set_volume(n["Sfx_Action_Bomb_Explo.wav"], 700); END,
        AT(420) o.play_once_more(n["Sfx_Action_Bomb_Explo.wav"]); END,
        AT(600) o.set_volume(n["Sfx_City_Zeppelin_Loop.wav"], 1'234); o.restart(n["Sfx_City_Zeppelin_Loop.wav"], true); END,
        AT(900) o.set_volume(n["Sfx_City_Zeppelin_Loop.wav"], 9'000); log.push_back(std::to_string(o.plays(n["Sfx_City_Zeppelin_Loop.wav"]))); END,
        AT(1100) o.set_volume(n["Sfx_City_Zeppelin_Loop.wav"], 12'000); o.restart(n["Sfx_Action_Bomb_Explo.wav"], false); END,
        AT(1500) o.stop(n["Sfx_City_Zeppelin_Loop.wav"]); log.push_back(std::to_string(o.plays(n["Sfx_City_Zeppelin_Loop.wav"]))); END,
        AT(1600) o.set_volume(n["Sfx_Action_Gun_Shoot.wav"], 5'000); for (int i = 0; i < 3; ++i) o.play_once_more(n["Sfx_Action_Gun_Shoot.wav"]); END,
        AT(2400) o.set_volume(n["Sfx_Action_Gun_Shoot.wav"], 0); o.play_once_more(n["Sfx_Action_Gun_Shoot.wav"]); o.set_volume(n["Sfx_Action_Gun_Shoot.wav"], 1); END,
        AT(2500) o.play_once_more(n["Sfx_Action_Gun_Shoot.wav"]); o.play_once_more(n["Sfx_Action_Gun_Shoot.wav"]); END}},
    {"music", 4200, {
        AT(0) n["m"] = o.open_stream("Music\\Mus_Jukebox_3.wav"); o.set_stream_volume(n["m"], 6'000); o.set_position(n["m"], 700'001); o.play(n["m"], true); END,
        AT(1200) log.push_back(std::to_string(o.position(n["m"]))); o.set_stream_volume(n["m"], 2'000); END,
        AT(2200) log.push_back(std::to_string(o.stream_plays(n["m"]))); o.set_stream_volume(n["m"], 10'000); END,
        AT(3300) log.push_back(std::to_string(o.position(n["m"]))); o.close_stream(n["m"]); END}},
    {"music that fades in", 2600, {
        AT(0) n["m"] = o.open_stream("Music\\Mus_Menue_Start.wav"); o.set_stream_volume(n["m"], 7'000); o.fade_in(n["m"], 1); END,
        AT(0) o.play(n["m"], true); END,
        AT(2400) o.close_stream(n["m"]); END}, true},
    {"speech to its end", 6000, {
        AT(0) n["s"] = o.open_stream("Speech\\Ber\\Koch_m_1.wav"); o.set_stream_volume(n["s"], 8'000); o.play(n["s"], false); END,
        AT(300) log.push_back(std::to_string(o.stream_plays(n["s"]))); END,
        AT(5800) log.push_back(std::to_string(o.stream_plays(n["s"])) + " " + std::to_string(o.position(n["s"]))); o.close_stream(n["s"]); END}},
    {"speech again and again", 7000, {
        AT(0) n["s"] = o.open_stream("Speech\\Ber\\Koch_m_1.wav"); o.set_stream_volume(n["s"], 8'000); o.play(n["s"], true); END,
        AT(6900) log.push_back(std::to_string(o.stream_plays(n["s"]))); o.close_stream(n["s"]); END}},
    {"two files", 7000, {
        AT(0) n["s"] = o.open_stream("Sfx\\Sfx_City_Building_Manufaktur.wav,Sfx\\Sfx_City_Building_Dock.wav"); o.set_stream_volume(n["s"], 4'000); o.play_and_close(n["s"]); END}},
    {"streams that nobody closes", 3000, {
        AT(0) for (const char* f : {"Sfx\\Sfx_City_Police.wav", "Sfx\\Sfx_City_Horns1.wav", "Speech\\Ber\\Kidz_w_1.wav"}) { const uint32_t s = o.open_stream(f); o.set_stream_volume(s, 5'000); o.play_and_close(s); } END,
        AT(700) const uint32_t s = o.open_stream("Sfx\\Sfx_City_Birds_Pass1.wav"); o.set_stream_volume(s, 9'999); o.play_and_close(s); END,
        AT(900) const uint32_t s = o.open_stream("Sfx\\No such file.wav"); o.set_stream_volume(s, 9'999); o.play_and_close(s); END}},
    {"groups", 3000, {
        AT(0) n["g"] = o.create_group(); n["e"] = o.load("sfx\\Sfx_Action_Coking.wav"); o.add_sound(n["g"], n["e"]); o.set_volume(n["e"], 8'000); o.restart(n["e"], true);
            n["m"] = o.open_stream("Music\\Mus_City_Ber_0.wav"); o.set_stream_volume(n["m"], 3'000); o.add_stream(n["g"], n["m"]); o.play(n["m"], false); END,
        AT(500) o.set_group_volume(n["g"], 1'500); END,
        AT(1500) o.set_group_volume(n["g"], 9'500); END,
        AT(2000) o.stop_group(n["g"]); log.push_back(std::to_string(o.plays(n["e"])) + std::to_string(o.stream_plays(n["m"]))); END,
        AT(2300) o.play(n["m"], false); END,
        AT(2900) o.close_stream(n["m"]); END}},
};
class OutputCompare : public Compare {};
} // namespace

TEST(SoundOutput, DeviceFailureRefusesTraffic) {
    audio::Mixer mixer;
    ASSERT_TRUE(SDL_SetHintWithPriority(SDL_HINT_AUDIO_DRIVER, "nonexistent-audio-driver", SDL_HINT_OVERRIDE));
    std::string error;
    const bool opened = mixer.open("", error);
    EXPECT_TRUE(SDL_ResetHint(SDL_HINT_AUDIO_DRIVER));
    ASSERT_FALSE(opened);
    int lookups = 0;
    audio::Player player(mixer, [&](std::string_view) { ++lookups; return formats::Bytes{}; });
    EXPECT_FALSE(player.open());
    for (int i = 0; i < 10; ++i) {
        const uint32_t stream = player.open_stream("traffic.wav");
        EXPECT_EQ(stream, 0u);
        player.play_and_close(stream);
    }
    EXPECT_EQ(lookups, 0);
}

TEST(SoundOutput, MutedAttacksAndVolumeChanges) {
    // A short, constant half-scale pulse at the mixer's rate.
    formats::Builder wave;
    wave.text("RIFF", 4).u32(52).text("WAVEfmt ", 8).u32(16).u16(1).u16(1).u32(48000).u32(96000).u16(2).u16(16).text("data", 4).u32(16);
    for (int i = 0; i < 8; ++i) wave.u16(16384);
    audio::Mixer mixer;
    audio::Player player(mixer, [&](std::string_view) -> formats::Bytes { return wave.bytes; });
    ASSERT_TRUE(player.open()); // manual mixing, no attempt to open a device
    const uint32_t sound = player.load("effect.wav");
    ASSERT_NE(sound, 0u);
    float block[16];
    mixer.set_volumes(100, 100, 0);
    player.restart(sound, true);
    player.play_once_more(sound);
    mixer.mix(block, 8);
    for (float sample : block) EXPECT_EQ(sample, 0);
    player.stop(sound);

    mixer.set_volumes(50, 100, 50);
    player.restart(sound, true);
    mixer.mix(block, 8);
    for (float sample : block) EXPECT_EQ(sample, 0.125f);
    mixer.set_volumes(100, 100, 100);
    mixer.mix(block, 8);
    for (int i = 0; i < 16; ++i) EXPECT_EQ(block[i], 0.125f + 0.375f * float(i / 2 + 1) / 8);
    player.stop(sound);

    const uint32_t stream = player.open_stream("traffic.wav");
    player.play(stream, false);
    ASSERT_TRUE(player.stream_plays(stream));
    mixer.set_volumes(0, 100, 100); // muted after start, before the first callback
    mixer.mix(block, 8);
    for (float sample : block) EXPECT_EQ(sample, 0);
}

TEST_F(OutputCompare, WhatIsHeard) {
    on_guest([&] {
        std::string error;
        static const auto archive = formats::Archive::open(*resolve_nocase(std::getenv("PC2_GAME_DIR"), "Resources/sound.pak"), error);
        ASSERT_TRUE(archive) << error;
        thiscall(0x547fd0, ref<addr>(kSound));                  // the music of the menu
        audio::Mixer& theirs = win32::mixer();
        theirs.close();                                         // this thread is the sound card now
        const uint64_t before = theirs.mixed_frames();
        Original original;
        for (const Script& script : kScripts) {
            audio::Mixer ours;
            audio::Player player(ours, [](std::string_view name) {
                const formats::Entry* const e = archive->find(formats::canonical_name(formats::Container::Sound, name));
                return e ? archive->data(*e) : formats::Bytes{};
            });
            std::map<std::string, uint32_t> names[2];
            Log logs[2];
            std::vector<float> sound[2];
            size_t next = 0;
            auto begin = clock::now();
            for (int ms_now = 0; ms_now < script.length; ms_now += 10) {
                std::this_thread::sleep_until(begin + ms(ms_now)); // the original reads its streams on a thread of its own
                for (; next < script.steps.size() && script.steps[next].ms <= ms_now; ++next) {
                    script.steps[next].run(original, names[0], logs[0]);
                    std::this_thread::sleep_for(kStart);        // its thread opens the files and starts the streams
                    begin += kStart;
                    script.steps[next].run(player, names[1], logs[1]);
                    // A fade goes on in the original while its thread is waited for, twice until the first sound.
                    if (script.fades && !next) for (int i = 0; i < 2 * kStart.count(); i += 10) { float silence[kBlock * 2]; ours.mix(silence, kBlock); }
                }
                for (int i = 0; i < 2; ++i) {
                    sound[i].resize(sound[i].size() + kBlock * 2);
                    (i ? ours : theirs).mix(sound[i].data() + sound[i].size() - kBlock * 2, kBlock);
                }
            }
            for (int silent = 0; silent < 60; std::this_thread::sleep_for(ms(10))) { // until nothing is left for the next script
                float block[kBlock * 2];
                theirs.mix(block, kBlock);
                silent = std::ranges::all_of(block, [](float v) { return v == 0; }) ? silent + 1 : 0;
            }
            EXPECT_EQ(logs[0], logs[1]) << script.name;
            double most = 0, level = 0;
            size_t first = 0, differ = 0, refilled = 0;
            for (size_t i = 0; i < sound[0].size(); ++i) {
                level = std::max(level, double(std::abs(sound[0][i])));
                const double d = std::abs(sound[0][i] - sound[1][i]);
                // The original's thread fills a half of its buffer again as soon as the other half begins. When it comes between two blocks,
                // the first sounds of the second one are interpolated with a neighbour that is new already. The player has no such gap.
                if (d > 1e-6 && i / 2 % kBlock < 4 && !script.fades) { ++refilled; continue; }
                if (d > 1e-6 && !differ++) first = i / 96;
                most = std::max(most, d);
            }
            std::cout << script.name << ": loudest sample " << level << ", greatest difference " << most << ", " << differ << " samples differ, the first at " << first << " ms; " << refilled << " differ where the original refilled its buffer\n";
            EXPECT_GT(level, 0.02) << script.name << " was silent";
            EXPECT_LE(refilled, size_t(script.length) / 500 * 4 * 4) << script.name << ": two frames, twice a second, for each of at most four streams";
            if (!script.fades) { EXPECT_LT(most, 1e-6) << script.name; continue; }
            // The original raises the volume by the clock, whenever its thread happens to run. So the loudness is compared, over 100 ms each;
            // it may be 100 ms ahead or behind, a tenth of this fade.
            constexpr size_t kPart = 4800 * 2;
            std::vector<double> loud[2];
            for (int i = 0; i < 2; ++i) for (size_t at = 0; at + kPart <= sound[i].size(); at += kPart) {
                double power = 0;
                for (size_t k = at; k < at + kPart; ++k) power += double(sound[i][k]) * sound[i][k];
                loud[i].push_back(std::sqrt(power / kPart));
            }
            const double allowed = 0.1 * std::ranges::max(loud[1]);
            for (size_t k = 0; k < loud[0].size(); ++k) {
                EXPECT_NEAR(loud[0][k], loud[1][k], allowed) << script.name << " at " << k * 100 << " ms";
            }
        }
        EXPECT_GT(theirs.mixed_frames(), before);
    });
}
