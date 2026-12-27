// Sound.
#include "port/sound.h"
#include "audio/player.h"
#include "core/paths.h"
#include "formats/archive.h"
#include "port/port.h"
#include "port/replacement.h"
#include "port/system.h"
#include "sim/texts.h"
#include "win32/internal.h"
#include <sys/mman.h>
#include <unistd.h>

namespace pc2::port {
using namespace guest;
namespace {
constexpr addr kOptions = 0x575090, kTimeGetTime = 0x55c294;

formats::Bytes find_sound(std::string_view name) {
    static const std::optional<formats::Archive> archive = [] {
        std::string error = "Resources/sound.pak is missing";
        const auto path = resolve_nocase(win32::g_options.game_dir, "Resources/sound.pak");
        auto a = path ? formats::Archive::open(*path, error) : std::nullopt;
        if (!a) log::error(log::Cat::Audio, "no sounds: {}", error);
        return a;
    }();
    const formats::Entry* const e = archive ? archive->find(formats::canonical_name(formats::Container::Sound, name)) : nullptr;
    if (!e) return {};
    const formats::Bytes data = archive->data(*e);
    // The mixer reads streams from here while they play. The disk shall not make it wait.
    const uintptr_t from = reinterpret_cast<uintptr_t>(data.data()) & ~uintptr_t(sysconf(_SC_PAGESIZE) - 1);
    madvise(reinterpret_cast<void*>(from), reinterpret_cast<uintptr_t>(data.data()) + data.size() - from, MADV_WILLNEED);
    return data;
}

struct Ports final : sim::SoundPorts {
    sim::SoundOutput& output() override {
        static audio::Player player(win32::mixer(), find_sound);
        return player;
    }
    sim::SoundOptions& options() override { return ref<sim::SoundOptions>(kOptions); }
    const char* language() override { return sim::texts()[0]; }
    uint32_t time_ms() override { return system_call(kTimeGetTime); }
} g_ports;

constexpr Replacement kFunctions[] = {
    {0x547030, "create sound", {0x6a, 0xff, 0x68, 0x7e, 0xb8}, [](Call& c) { ref<sim::Sound>(c.r.ecx).create(); c.r.eax = c.r.ecx; }, 0, true},
    native<&sim::Sound::destroy>               (0x5471d0, "destroy sound",              {0x6a, 0xff, 0x68, 0x9e, 0xb8}),
    native<&sim::Sound::apply_language>        (0x547580, "apply language of voices",   {0x56, 0x8b, 0xf1, 0x8a, 0x86}),
    native<&sim::Sound::turn>                  (0x5475a0, "turn sound",                 {0x8b, 0x44, 0x24, 0x04, 0x53}),
    native<&sim::Sound::enter_town>            (0x5476f0, "sounds of town",             {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    native<&sim::Sound::copy_options>          (0x547770, "copy sound options",         {0x8b, 0x44, 0x24, 0x04, 0x8b}),
    native<&sim::Sound::set_options>           (0x5477a0, "set sound options",          {0x56, 0x57, 0x8b, 0x7c, 0x24}),
    native<&sim::Sound::choose_language>       (0x5479c0, "choose language of voices",  {0x8a, 0x44, 0x24, 0x04, 0x8a}),
    native<&sim::Sound::change_tested_volume>  (0x547ba0, "change tested volume",       {0x8b, 0x44, 0x24, 0x04, 0x56}),
    native<&sim::Sound::begin_volume_test>     (0x547c60, "begin volume test",          {0x81, 0xec, 0x04, 0x01, 0x00}),
    native<&sim::Sound::end_volume_test>       (0x547de0, "end volume test",            {0x55, 0x56, 0x8b, 0xf1, 0x57}),
    native<&sim::Sound::choose_music>          (0x547e70, "choose music",               {0x81, 0xec, 0x04, 0x01, 0x00}),
    native<&sim::Sound::stop_music>            (0x547fd0, "stop music",                 {0x56, 0x8b, 0xf1, 0x8b, 0x56}),
    native<&sim::Sound::play>                  (0x548040, "play effect",                {0x8a, 0x81, 0xfc, 0x00, 0x00}),
    native<&sim::Sound::play_message>          (0x548070, "sound of message",           {0x56, 0x8b, 0xf1, 0x8a, 0x86}),
    native<&sim::Sound::play_building>         (0x5480c0, "sound of building",          {0x81, 0xec, 0x08, 0x01, 0x00}),
    native<&sim::Sound::play_in_restaurant>    (0x548210, "sound in restaurant",        {0x56, 0x8b, 0xf1, 0x8a, 0x86}),
    native<&sim::Sound::play_once_more>        (0x5482e0, "play effect again",          {0x8a, 0x81, 0xfc, 0x00, 0x00}),
    native<&sim::Sound::play_in_shown_city>    (0x548300, "sound in shown city",        {0x57, 0x8b, 0xf9, 0x8a, 0x87}),
    native<&sim::Sound::enter_restaurant>      (0x5483d0, "sounds of restaurant",       {0x56, 0x8b, 0xf1, 0x8a, 0x86}),
    native<&sim::Sound::change_restaurant>     (0x548430, "sounds of other restaurant", {0x56, 0x8b, 0xf1, 0x8a, 0x86}),
    native<&sim::Sound::adapt_ambience>        (0x548480, "adapt sounds of restaurant", {0x8a, 0x81, 0xfc, 0x00, 0x00}),
    native<&sim::Sound::leave_restaurant>      (0x5484b0, "end sounds of restaurant",   {0x56, 0x8b, 0xf1, 0x8a, 0x86}),
    native<&sim::Sound::enter_city>            (0x548510, "sounds of city",             {0x56, 0x8b, 0xf1, 0x8a, 0x86}),
    native<&sim::Sound::set_height>            (0x548570, "sounds from height",         {0x8b, 0x44, 0x24, 0x04, 0x83}),
    native<&sim::Sound::tick>                  (0x548780, "tick of sound",              {0x81, 0xec, 0x08, 0x01, 0x00}),
    native<&sim::Sound::leave_city>            (0x548a00, "end sounds of city",         {0x83, 0xec, 0x08, 0x56, 0x8b}),
    native<&sim::Sound::play_alarm_music>      (0x548d70, "alarm music",                {0x8a, 0x81, 0xfc, 0x00, 0x00}),
    native<&sim::Sound::play_siren>            (0x548d90, "siren",                      {0x8a, 0x81, 0xfc, 0x00, 0x00}),
    native<&sim::Sound::stop_statement>        (0x548db0, "end statement",              {0x56, 0x8b, 0xf1, 0x8a, 0x86}),
    native<&sim::Sound::play_statement>        (0x548e00, "play statement",             {0x81, 0xec, 0x04, 0x01, 0x00}),
    native<&sim::Sound::advise>                (0x548ed0, "advise",                     {0x51, 0x8a, 0x81, 0xfc, 0x00}),
    native<&sim::Sound::tell_mission>          (0x549070, "tell mission",               {0x81, 0xec, 0x08, 0x01, 0x00}),
    native<&sim::Sound::stop_mission>          (0x549170, "end mission text",           {0x56, 0x8b, 0xf1, 0x8a, 0x86}),
    native<&sim::Sound::tell_tutorial>         (0x5491c0, "tell tutorial",              {0x81, 0xec, 0x04, 0x01, 0x00}),
    native<&sim::Sound::say_in_restaurant>     (0x549970, "say in restaurant",          {0x8a, 0x81, 0xfc, 0x00, 0x00}),
    native<&sim::Sound::greet>                 (0x5499b0, "greet",                      {0x8a, 0x81, 0xfc, 0x00, 0x00}),
    native<&sim::Sound::say>                   (0x5499f0, "say",                        {0x81, 0xec, 0x08, 0x01, 0x00}),
    native<&sim::Sound::play_town_building>    (0x549e80, "sound of town building",     {0x81, 0xec, 0x04, 0x01, 0x00}),
    native<&sim::Sound::play_glossary_person>  (0x549f50, "voice in glossary",          {0x51, 0x8a, 0x81, 0xfc, 0x00}),
    native<&sim::Sound::play_glossary_building>(0x54a2a0, "building in glossary",       {0x8a, 0x81, 0xfc, 0x00, 0x00}),
    native<&sim::Sound::play_glossary_house>   (0x54a490, "house in glossary",          {0x8a, 0x81, 0xfc, 0x00, 0x00}),
    {0x54a5d0, "DirectSound of the sounds", {0x51, 0x8b, 0x41, 0x08, 0x85}, [](Call& c) { c.r.eax = 0; }, 0, true}, // for the films, which have their own sound
};
} // namespace

sim::SoundPorts& sound_ports() { return g_ports; }
std::span<const Replacement> sound_functions() { return kFunctions; }
void connect_sound() { sim::set_sound_ports(g_ports); }
void install_sound() {
    connect_sound();
    install(kFunctions);
}
} // namespace pc2::port
