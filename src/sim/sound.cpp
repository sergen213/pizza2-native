// Music, sounds, voices and the noises of the town.
#include "sim/sound.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include "sim/animation.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/map.h"
#include "sim/menu_windows.h"
#include "sim/person.h"
#include "sim/restaurant.h"
#include "sim/rounding.h"
#include "sim/sprite_library.h"
#include "sim/warehouse.h"

namespace pc2::sim {
namespace {
SoundPorts* g_ports = nullptr;
SoundOutput& output() { return g_ports->output(); }
SoundOptions& options() { return g_ports->options(); }

constexpr uint32_t kUsualVolume = 5'000;        // of music and speech
constexpr int kPath = 260;

struct FileName {
    char text[kPath];
    template <class... A> explicit FileName(const char* format, A... a) { std::snprintf(text, sizeof text, format, a...); }
    operator const char*() const { return text; }
};

constexpr const char* kEffectFiles[kEffects] = {
    "Sfx_Makepizza_Cut_Food.wav", "Sfx_Makepizza_Push_Meet.wav", "Sfx_Makepizza_Push_Gemuese.wav", "Sfx_Makepizza_Push_Cheese.wav",
    "Sfx_Makepizza_Push_Fish.wav", "Sfx_Makepizza_Push_Obst.wav", "Sfx_Makepizza_Push_Herb.wav", "Sfx_Makepizza_Push_Clear.wav",
    "Sfx_Makepizza_Push_Undo_Redo.wav", "Sfx_Makepizza_Put_Food.wav", "Sfx_Makepizza_Put_Trash.wav", "Sfx_Makepizza_Recut_Food.wav",
    "Sfx_Makepizza_Take_Food.wav", "Sfx_Makepizza_Touch_Cutter.wav", "Sfx_Makepizza_Touch_Trash.wav", "Sfx_Menue_Push_Arrow.wav",
    "Sfx_Menue_Push_Big.wav", "Sfx_Menue_Push_Sidebar.wav", "Sfx_Menue_Push_Textfield.wav", "Sfx_Menue_Remove_Message.wav",
    "Sfx_Menue_Take_Message.wav", "Sfx_Menue_Take_Slider.wav", "Sfx_Menue_Incoming_Message.wav", "Sfx_City_Zeppelin_Loop.wav",
    "Sfx_City_Ground_Layer_Loop.wav", "Sfx_Action_Silence_Loop.wav", "Sfx_Action_Ambience_Loop.wav",
    // from here on in the group of the restaurant
    "Sfx_Action_Bomb_Explo.wav", "Sfx_Action_Bomb_Tick.wav", "Sfx_Action_Brocken_Chair.wav", "Sfx_Action_Brocken_Table.wav",
    "Sfx_Action_Engel.wav", "Sfx_Action_Gun_Shoot.wav", "Sfx_Action_Holzwurm.wav", "Sfx_Action_Kakerlake.wav",
    "Sfx_Action_MG_Shoot.wav", "Sfx_Action_Moebel_Beat.wav", "Sfx_Action_People_Crying.wav", "Sfx_Action_People_Gestank_Ekel.wav",
    "Sfx_Action_People_Ungeziefer_Ekel.wav", "Sfx_Action_Person_Beat.wav", "Sfx_Action_Pistol_Shoot.wav", "Sfx_Action_Punk_Poebeln.wav",
    "Sfx_Action_Punk_Spruehen.wav", "Sfx_Action_Rat.wav", "Sfx_Action_Stinkbomb.wav", "Sfx_Action_Teufel.wav",
    "Sfx_Action_Boden_Wischen.wav", "Sfx_Action_Drop_Kiste.wav", "Sfx_Action_Pay_Pizza.wav", "Sfx_Action_Coking.wav",
    "Sfx_Action_Kammerjaeger.wav",
};
constexpr int kGeneralEffects = 27;

constexpr const char* kGuardFiles[Sound::kGuards][2] = {
    {"Wache_m_3.WAV", "Wache_m_4.WAV"}, {"Schlaeger_m_3.WAV", "Schlaeger_m_4.WAV"},
    {"Gaengster_m_3.WAV", "Gaengster_m_4.WAV"}, {"Polizei_m_3.WAV", "Polizei_m_4.WAV"},
};

constexpr const char* kMusicFiles[Sound::kMusic] = {
    "Mus_Menue_Start.wav", "Mus_Menue_Statistic_Options.wav", "Mus_Menue_Make.wav", "Mus_Jukebox_0.wav", "Mus_Jukebox_1.wav", "Mus_Jukebox_2.wav",
    "Mus_Jukebox_3.wav", "Mus_Jukebox_4.wav", "Mus_Jukebox_5.wav", "Mus_Jukebox_6.wav", "Mus_Jukebox_7.wav", "Mus_Jukebox_8.wav",
};
constexpr int32_t kNoMusic = -1, kMenuMusic = 0, kOfficeMusic = 1, kPizzaMusic = 2, kFirstJukebox = 3;

constexpr int32_t kSpecialBuilding = 11, kBranch = 15, kStore = 16, kHeadquarters = 28;
constexpr const char* kBuildingFiles[] = {
    "Living", "Scool", "Bigstore", "Dock", "Cinema", "Playground", "Park", "Living", "Pub", "Uni", "Buero", nullptr, "Manufaktur", "Bank",
    "Hotel", "Filiale", "Lager", "Police", "Church", "Lieferant", "Empty_Filiale_Small", "Empty_Filiale_Medium", "Empty_Filiale_Big",
    "Prison", "Stadion", "Stadtverwaltung", "Umbau", "Plakat", "HQ", "Empty_Stock_Small", "Empty_Stock_Medium", "Empty_Stock_Big",
    "UStation", "Oper", "Trainstation", "Ruine",
};
constexpr const char* kTowns[] = {"Ber", "Lon", "Mad", "Mos", "Par", "Rio", "Rom", "Syd", "Tok", "Yor"};

constexpr const char* kTrafficFiles[] = {
    "Sfx_City_Lkw_Pass1.wav", "Sfx_City_Lkw_Pass2.wav", "Sfx_City_Lkw_Pass3.wav", "Sfx_City_Lkw_Pass4.wav", "Sfx_City_Lkw_Start1.wav",
    "Sfx_City_Pkw_Start1.wav", "Sfx_City_Train_Arrives.wav", "Sfx_City_Train_Pass1.wav", "Sfx_City_Train_Pass2.wav",
    "Sfx_City_UGround_Pass1.wav", "Sfx_City_UGround_Pass2.wav", "Sfx_City_Horns1.wav", "Sfx_City_Horns2.wav", "Sfx_City_Horns3.wav",
    "Sfx_City_Birds_Pass1.wav", "Sfx_City_Birds_Pass2.wav",
};
// How the traffic sounds in the course of a day. Between two entries both numbers change evenly.
struct Traffic { int32_t from_hour, pause; float volume; };
constexpr Traffic kTraffic[] = {{0, 30, 0.4f}, {5, 25, 0.6f}, {6, 15, 1.0f}, {12, 25, 0.8f}, {16, 10, 1.0f}, {20, 20, 0.5f}};

// The middle of the picture for each height of the view, and how far away the airship is still heard.
struct Hearing { int32_t x, y, distance; float volume; };
constexpr Hearing kHearing[] = {{425, 335, 1000, 1.0f}, {750, 630, 1200, 0.7f}, {1400, 1000, 1300, 0.5f}};
constexpr int32_t kPlaneMiddle = 256;

// Everybody who can speak. Numbers up to Role::Tourist are the groups of guests.
enum Group : int32_t { Anybody = 0, Staff = 1, Armed = 2, Townspeople = 3 };
struct Voice {
    Role speaker;
    const char* name;
    int32_t counter;
    bool two_greetings;                         // in turn; the others only have the first
    Group group;
};
constexpr Voice kVoices[] = {
    {Role(0), "Kidz", 0, true, Anybody}, {Role(1), "Teens", 1, true, Anybody}, {Role(2), "Studies", 2, true, Anybody}, {Role(3), "Prolls", 3, true, Anybody},
    {Role(4), "Yuppie", 4, true, Anybody}, {Role(5), "Bonzen", 5, true, Anybody}, {Role(6), "Grufties", 6, true, Anybody},
    {Role(7), "Touris", 7, true, Anybody},
    {Role::FatMan, "Fatman", 21, false, Anybody}, {Role::Celebrity, "VIP", 20, true, Anybody}, {Role::CelebrityGuest, "VIP", 20, true, Anybody},
    {Role::Punk, "Punk", 16, true, Anybody}, {Role::Courier, "Kurier", 15, true, Anybody}, {Role::FlyerBoy, "Junge", 24, false, Anybody},
    {Role::Cook, "Koch", 8, false, Staff}, {Role::Manager, "Manager", 10, false, Staff}, {Role::Waiter, "Servicek", 9, false, Staff},
    {Role::ErrandBoy, "Laufbursche", 11, false, Staff},
    {Role::Policeman, "Polizei", 17, false, Armed}, {Role::Guard, "Wache", 12, true, Armed}, {Role::Gangster, "Gaengster", 14, true, Armed},
    {Role::Thug, "Schlaeger", 13, true, Armed},
    {Role::Official, "Beamter", 18, false, Townspeople}, {Role::Cleaner, "Reinigungst", 23, false, Townspeople},
    {Role::Mayor, "Buergerm", 19, false, Townspeople}, {Role::Exterminator, "Kammerjae", 22, false, Townspeople},
};
int32_t guard_of(Role speaker) {
    switch (speaker) {
    case Role::Thug: return 1;
    case Role::Gangster: return 2;
    case Role::Policeman: return 3;
    default: return 0;
    }
}

uint32_t share_of(uint32_t volume, double share) { return uint32_t(truncate(double(volume) * share)); }
void count_down(int32_t& n) { if (n > 0) --n; }
} // namespace

void set_sound_ports(SoundPorts& p) { g_ports = &p; }

void SoundOptions::repair() {
    if (effects > kFullVolume) effects = kFullVolume;
    if (music > kFullVolume) music = kUsualVolume;
    if (speech > kFullVolume) speech = kUsualVolume;
}

// ---- opening and options ----------------------------------------------------------------------------------
void Sound::create() {
    random_thread() = host().thread_id();
    host().random_state() = g_ports->time_ms();
    lock().create();
    on() = opened() = language_changed() = sample_is_own() = no_statements() = false;
    loaded_voices() = Voices::None;
    device() = music_stream() = statement_stream() = sample_stream() = restaurant_group() = city_group() = 0;
    statement() = Statement::None;
    wanted_city_music() = city_music() = Silence;
    tested_volume() = 0;
    music() = mission_told() = tutorial_told() = -1;
    city_visits_without_music() = until_traffic() = alarm_left() = until_hurry() = until_greeting() = until_disgust() = until_reminder() = 0;
    traffic_volume() = height_volume() = 1;
    change_music_at_once() = in_city() = in_restaurant() = zeppelin_plays() = false;
    alarm_position() = 0;
    options().repair();
    volume(Volume::Effects) = options().effects;
    volume(Volume::Music) = scaled(options().music);
    volume(Volume::Speech) = scaled(options().speech);
    std::fill_n(&effect(0), kEffects, 0);
    std::fill_n(&guard_sound(0, 0), kGuards * 2, 0);
    std::fill_n(music_positions(), kMusic, 0);
    std::memset(town(), 0, 4);
    std::fill_n(&counter(0), kCounters, 1);
}
void Sound::destroy() {
    if (device()) output().close();
    lock().destroy();
}

void Sound::turn(bool wanted) {
    if (!wanted) {
        if (!device()) return;
        output().close();
        device() = music_stream() = statement_stream() = sample_stream() = restaurant_group() = city_group() = 0;
        statement() = Statement::None;
        std::fill_n(&guard_sound(0, 0), kGuards * 2, 0);
        on() = opened() = false;
        loaded_voices() = Voices::None;
        return;
    }
    if (device()) return;
    options().repair();
    opened() = output().open();
    if (!opened()) return;
    device() = 1;
    on() = true;
    restaurant_group() = output().create_group();
    city_group() = output().create_group();
    load_effects();
    set_options(options());
    load_guards();
}
void Sound::load_effects() {
    // The original gives up at the first of these files that is missing, but not in the second part.
    for (int i = 0; i < kGeneralEffects; ++i)
        if (!(effect(i) = output().load(FileName("sfx\\%s", kEffectFiles[i])))) break;
    for (int i = kGeneralEffects; i < kEffects; ++i)
        if ((effect(i) = output().load(FileName("sfx\\%s", kEffectFiles[i])))) output().add_sound(restaurant_group(), effect(i));
}
// The shouts of the guards are always in memory. Nothing happens while the right language is there or no town is known.
void Sound::load_guards() {
    const bool own = options().own_language;
    const Voices wanted = own ? Voices::OwnLanguage : Voices::OfTown;
    if (!town()[0] || loaded_voices() == wanted || !on()) return;
    loaded_voices() = wanted;
    const char* const directory = own ? g_ports->language() : town();
    for (int i = 0; i < kGuards; ++i) {
        for (int k = 0; k < 2; ++k) {
            uint32_t& sound = guard_sound(i, k);
            if (sound) output().unload(sound);
            sound = output().load(FileName("speech\\%s\\%s", directory, kGuardFiles[i][k]));
            output().add_sound(restaurant_group(), sound);
        }
    }
}

void Sound::copy_options(SoundOptions& to) { to = options(); }
void Sound::set_options(const SoundOptions& o) {
    options() = o;
    load_guards();
    volume(Volume::Effects) = o.effects;
    volume(Volume::Music) = scaled(o.music);
    volume(Volume::Speech) = scaled(o.speech);
}
void Sound::choose_language(bool own) {
    if (options().own_language == own) return;
    options().own_language = own;
    language_changed() = true;
}
void Sound::apply_language() {
    if (!language_changed()) return;
    load_guards();
    language_changed() = false;
}
void Sound::enter_town() {
    std::strcpy(town(), game().city(game().current_city())->short_name());
    load_guards();
    city_visits_without_music() = until_traffic() = 0;
    height_volume() = 1;
    wanted_city_music() = Silence;
}

// Music and speech are as loud as the effects when their slider is in the middle. The upper half leads to full volume.
uint32_t Sound::scaled(uint32_t option) const {
    const double effects = std::min(double(options().effects) * double(0.0001f), 1.0);
    uint32_t v;
    if (option <= kUsualVolume) v = share_of(option, effects * 2);
    else {
        const uint32_t middle = uint32_t(truncate(effects * kFullVolume));
        v = middle + uint32_t(truncate(double(kFullVolume - middle) * int32_t(option - kUsualVolume) * double(0.0002f)));
    }
    return std::min(v, kFullVolume);
}
// Returns whether something changed.
bool Sound::set_volume(Volume which, uint32_t value) {
    value = std::min(value, kFullVolume);
    if (which == Volume::Effects) {
        const bool changed = options().effects != value;
        options().effects = volume(Volume::Effects) = value;
        volume(Volume::Music) = scaled(options().music);
        volume(Volume::Speech) = scaled(options().speech);
        return changed;
    }
    if (which != Volume::Music && which != Volume::Speech) return false;
    (which == Volume::Music ? options().music : options().speech) = value;
    const uint32_t before = volume(which);
    volume(which) = scaled(value);
    return volume(which) != before;
}

void Sound::begin_volume_test(Volume which) {
    tested_volume() = int32_t(which);
    if (!on()) return;
    if (which == Volume::Speech) {
        if (stream_plays(statement_stream())) { sample_stream() = statement_stream(); return; }
        sample_stream() = output().open_stream("Speech\\Statements_01.wav");
        output().set_stream_volume(sample_stream(), volume(Volume::Speech));
        output().play(sample_stream(), true);
        sample_is_own() = true;
        return;
    }
    if (which == Volume::Effects) {
        sample_stream() = stream_plays(statement_stream()) ? statement_stream() : 0;
        output().set_volume(effect(Effect::Zeppelin), volume(Volume::Effects));
        output().restart(effect(Effect::Zeppelin), true);
    } else if (which != Volume::Music) return;
    if (music_stream() || music() < 0 || music() >= kMusic) return; // it was silent because its volume was 0
    music_stream() = output().open_stream(FileName("Music\\%s", kMusicFiles[music()]));
    output().set_position(music_stream(), music_positions()[music()]);
    output().set_stream_volume(music_stream(), volume(Volume::Music));
    output().play(music_stream(), true);
}
void Sound::change_tested_volume(uint32_t value) {
    const Volume which = Volume(tested_volume());
    if (!set_volume(which, value) || !on()) return;
    if (which == Volume::Effects) output().set_volume(effect(Effect::Zeppelin), volume(Volume::Effects));
    if (which != Volume::Speech && music_stream()) output().set_stream_volume(music_stream(), volume(Volume::Music));
    if (which != Volume::Music && sample_stream()) output().set_stream_volume(sample_stream(), volume(Volume::Speech));
}
void Sound::end_volume_test() {
    const Volume which = Volume(tested_volume());
    tested_volume() = 0;
    if (!on()) return;
    const Locked locked(lock());
    if (which == Volume::Effects) output().stop(effect(Effect::Zeppelin));
    else if (which == Volume::Speech) {
        if (sample_is_own()) { output().close_stream(sample_stream()); sample_is_own() = false; }
        sample_stream() = 0;
    } else if (which != Volume::Music) return;
    if (!volume(Volume::Music)) stop_music();
}

// ---- playing -----------------------------------------------------------------------------------------------
int32_t Sound::random(int32_t low, int32_t high) {
    if (random_thread() != host().thread_id()) {
        host().random_state() = g_ports->time_ms();
        random_thread() = host().thread_id();
    }
    return std::clamp(sim::random().next() * (high - low + 1) / 0x8000 + low, low, high);
}
bool Sound::stream_plays(uint32_t stream) { return stream && output().stream_plays(stream); }
void Sound::restart(uint32_t sound, bool repeat, float share) {
    if (!volume(Volume::Effects)) return;
    output().set_volume(sound, share_of(volume(Volume::Effects), share));
    output().restart(sound, repeat);
}
void Sound::start_once_more(uint32_t sound) {
    if (!volume(Volume::Effects)) return;
    output().set_volume(sound, volume(Volume::Effects));
    output().play_once_more(sound);
}
void Sound::play_file(const char* file, Volume which, float share, uint32_t group) {
    if (!volume(which)) return;
    const uint32_t stream = output().open_stream(file);
    if (group) output().add_stream(group, stream);
    output().set_stream_volume(stream, share_of(volume(which), share));
    output().play_and_close(stream);
}
uint32_t Sound::start_stream(const char* file, Volume which, bool repeat, uint32_t position, bool fade) {
    if (!volume(which)) return 0;
    const uint32_t stream = output().open_stream(file);
    output().set_stream_volume(stream, volume(which));
    if (position) output().set_position(stream, position);
    if (fade) output().fade_in(stream, 1);
    output().play(stream, repeat);
    return stream;
}

void Sound::play(int32_t number) { if (on() && number >= 0) restart(effect(number), false, 1); }
void Sound::play_message(int32_t kind) {
    constexpr int32_t kSilentKind = 7;
    if (on() && kind != kSilentKind && !output().plays(effect(Effect::MessageArrives))) play(int32_t(Effect::MessageArrives));
}
void Sound::play_once_more(int32_t number) { if (on()) start_once_more(effect(number)); }
void Sound::play_in_shown_city(int32_t number) {
    if (on() && game().shown_map() == game().city(game().current_city())->map()) start_once_more(effect(number));
}
void Sound::play_in_restaurant(Restaurant* r, int32_t number) {
    if (!on() || game().view() != Game::RestaurantView || game().shown_restaurant().get() != r) return;
    switch (Effect(number)) {
    case Effect::PeopleCry: case Effect::PeopleSmellSomething: case Effect::PeopleSeeVermin:
        if (until_disgust()) return;
        until_disgust() = 50;
        restart(effect(number), false, 1);
        return;
    case Effect::Cooking:
        if (!output().plays(effect(number))) restart(effect(number), false, 1);
        return;
    default:
        start_once_more(effect(number));
    }
}
void Sound::play_siren() { if (on()) play_file("Sfx\\Sfx_City_Police.wav", Volume::Effects, 1, 0); }

// ---- buildings -------------------------------------------------------------------------------------------------
// size: 1 to 3 for branches and stores, 1 to 6 for headquarters, 0 when it does not matter.
void Sound::play_building(int32_t kind, int32_t size) {
    if (!on() || kind < 0 || kind >= int32_t(std::size(kBuildingFiles))) return;
    float share = 1;
    if ((kind == kBranch || kind == kStore) && size >= 1 && size <= 3) share = float(size * double(1.0f / 3));
    if (kind == kHeadquarters && size >= 1 && size <= 6) {
        constexpr float kShares[] = {0.4f, 0.5f, 0.6f, 0.7f, 0.8f, 1.0f};
        share = kShares[size - 1];
    }
    const FileName file = kind == kSpecialBuilding ? FileName("Sfx\\Sfx_City_Building_Special_%s.wav", town())
        : FileName("Sfx\\Sfx_City_Building_%s.wav", kBuildingFiles[kind]);
    play_file(file, Volume::Effects, share, 0);
}
void Sound::play_town_building(int32_t number) {
    if (!on() || number < 0 || number >= int32_t(std::size(kTowns))) return;
    play_file(FileName("Sfx\\Sfx_City_Building_Special_%s.wav", kTowns[number]), Volume::Effects, 1, 0);
}
void Sound::play_glossary_building(int32_t entry) {
    constexpr int kFactoryAndDock = 11;
    constexpr int8_t kKinds[] = {0, 1, 2, 18, 4, 5, 6, 7, 8, 9, 10, -1, 13, 14, 24, 11, 33, 25, 23, 19, 22, 26, 35};
    if (!on() || entry < 0 || entry >= int32_t(std::size(kKinds))) return;
    if (entry == kFactoryAndDock) play_file("Sfx\\Sfx_City_Building_Manufaktur.wav,Sfx\\Sfx_City_Building_Dock.wav", Volume::Effects, 1, 0);
    else play_building(kKinds[entry], 0);
}
void Sound::play_glossary_house(int32_t entry) {
    constexpr struct { int8_t kind, size; } kHouses[] = {{20, 0}, {21, 0}, {22, 0}, {29, 0}, {30, 0}, {31, 0}, {28, 1}, {28, 2}, {28, 3}, {28, 4}, {28, 5},
        {28, 6}, {17, 0}};
    if (on() && entry >= 0 && entry < int32_t(std::size(kHouses))) play_building(kHouses[entry].kind, kHouses[entry].size);
}

// ---- music --------------------------------------------------------------------------------------------------------
void Sound::stop_music() {
    if (!music_stream()) return;
    if (music() >= 0 && music() < kMusic) music_positions()[music()] = output().position(music_stream());
    else if (music() == Alarm) alarm_position() = output().position(music_stream());
    output().close_stream(music_stream());
    music_stream() = 0;
}
void Sound::choose_music() {
    const Locked locked(lock());
    int32_t wanted = kNoMusic;
    if (!has_game()) wanted = kMenuMusic;
    else switch (game().view()) {
    case Game::RestaurantView:
        if (Restaurant* const r = game().shown_restaurant().get(); r && r->music() != kNoMusic) wanted = r->music() + kFirstJukebox;
        else stop_music();
        break;
    case Game::PizzaView: wanted = kPizzaMusic; break;
    case Game::StatisticsView: case Game::SystemView: wanted = kOfficeMusic; break;
    case result_view::kLost: case result_view::kPoints: case result_view::kCurves: case result_view::kNotFulfilled:
        if (statement_stream()) close_statement();
        [[fallthrough]];
    case result_view::kCampaigns: wanted = kMenuMusic; break;
    default: break;
    }
    if (music() >= Silence && wanted == kNoMusic) return;           // the music of the city goes on
    if (wanted == music() && music_stream()) return;
    stop_music();
    music() = wanted;
    if (wanted == kNoMusic || !on()) return;
    if (volume(Volume::Music)) music_stream() = start_stream(FileName("Music\\%s", kMusicFiles[wanted]), Volume::Music, true, music_positions()[wanted], true);
}
void Sound::play_city_music(int32_t wanted) {
    if (!on()) return;
    const Locked locked(lock());
    stop_music();
    music() = wanted;
    // The original also starts a stream for the alarm, but forgot its file name: it opens whatever lies on its stack, and
    // nothing is heard.
    if (wanted < Daytime || wanted > Morning) return;
    music_stream() = start_stream(FileName("Music\\Mus_City_%s_%d.wav", town(), wanted - Daytime), Volume::Music, false, 0, true);
}
void Sound::play_alarm_music() { if (on()) alarm_left() = 500; }

// ---- restaurants -----------------------------------------------------------------------------------------------------
// The more people carry weapons, the louder.
void Sound::adapt_ambience(Restaurant* r) {
    if (!on() || !in_restaurant() || game().view() != Game::RestaurantView) return;
    change_ambience(r);
}
void Sound::change_ambience(Restaurant* r) {
    constexpr uint32_t kMany = 40;
    // none is shown when a game ends in a restaurant; the original crashes
    if (!r || !volume(Volume::Effects) || game().shown_restaurant().get() != r) return;
    const uint32_t share = std::min(uint32_t(r->count_guests()) * kFullVolume / kMany, kFullVolume);
    output().set_volume(effect(Effect::RestaurantAmbience), share * volume(Volume::Effects) / kFullVolume);
}
void Sound::enter_restaurant(Restaurant* r) {
    if (!on()) return;
    change_ambience(r);
    if (in_restaurant()) return;
    restart(effect(Effect::RestaurantSilence), true, 1);
    if (volume(Volume::Effects)) output().restart(effect(Effect::RestaurantAmbience), true);
    in_restaurant() = true;
}
void Sound::change_restaurant(Restaurant* r) {
    if (!on() || !in_restaurant()) return;
    if (volume(Volume::Effects)) output().stop_group(restaurant_group());
    change_ambience(r);
}
void Sound::leave_restaurant() {
    if (!on() || !in_restaurant()) return;
    in_restaurant() = false;
    if (!volume(Volume::Effects)) return;
    output().stop(effect(Effect::RestaurantSilence));
    output().stop(effect(Effect::RestaurantAmbience));
    output().stop_group(restaurant_group());
}

// ---- city ---------------------------------------------------------------------------------------------------------------
void Sound::enter_city() {
    if (!on() || in_city()) return;
    restart(effect(Effect::CityGround), true, height_volume());
    // Music comes on every fourth visit.
    if (city_visits_without_music() > 0) --city_visits_without_music();
    else city_visits_without_music() = 3;
    in_city() = true;
}
void Sound::set_height(int32_t height) {
    if (height == 0) {
        if (height_volume() == 1) return;
        height_volume() = 1;
    } else if (height == 1) height_volume() = 0.5f;
    else if (height == 2) height_volume() = 0.3f;
    else return;
    if (!in_city() || !on() || !volume(Volume::Effects)) return;
    const uint32_t v = share_of(volume(Volume::Effects), height_volume());
    output().set_volume(effect(Effect::CityGround), v);
    output().set_group_volume(city_group(), share_of(v, traffic_volume()));
}
void Sound::leave_city() {
    if (!on() || !in_city()) return;
    const Locked locked(lock());
    stop_zeppelin();
    if (volume(Volume::Effects)) output().stop(effect(Effect::CityGround));
    in_city() = false;
    until_traffic() = 0;
    // what still passes by
    if (volume(Volume::Effects)) output().set_group_volume(city_group(), uint32_t(truncate(double(traffic_volume()) * volume(Volume::Effects) * 0.3)));
    stop_music();
}
void Sound::stop_zeppelin() {
    if (!zeppelin_plays()) return;
    output().stop(effect(Effect::Zeppelin));
    zeppelin_plays() = false;
}
// The airships of the companies are the louder the closer they are to the middle of the picture.
void Sound::adapt_zeppelin() {
    const Locked locked(lock());
    if (!in_city()) return;
    constexpr double kThird = 1.0f / 3;
    Map& map = *game().city(game().current_city())->map();
    SpriteLibrary& library = *map.library();
    AnimationSet& planes = *library.planes();
    const int32_t height = game().view_height();
    const Hearing& ear = kHearing[height];
    float near = 0;
    for (int i = 0; i < kCompanies; ++i) {
        const int32_t plane = library.company_planes()[i];
        int32_t x = 0, y = 0;
        if (plane < 0 || plane >= planes.capacity() || !planes.animations()[plane].running || !planes.position(plane, x, y)) continue;
        x += kPlaneMiddle - (ear.x + map.wanted_view_x());
        y += kPlaneMiddle - (ear.y + map.wanted_view_y());
        const int32_t distance = truncate(std::sqrt(double(x * x + y * y)));
        if (distance <= ear.distance) near = float(kThird - double(distance) / ear.distance * kThird + near);
    }
    if (!(near > 0)) return stop_zeppelin();
    near = std::min(near, 1.0f);
    if (zeppelin_plays()) output().set_volume(effect(Effect::Zeppelin), share_of(volume(Volume::Effects), double(ear.volume) * near));
    else {
        restart(effect(Effect::Zeppelin), true, float(double(ear.volume) * near));
        zeppelin_plays() = true;
    }
}
void Sound::tick(int32_t hour, int32_t minute) {
    if (!on()) return;
    count_down(until_hurry());
    count_down(until_disgust());
    count_down(until_greeting());
    const bool alarm = alarm_left() > 0;
    if (alarm) wanted_city_music() = --alarm_left() ? Alarm : Silence;
    if (!in_city()) { city_music() = Silence; return; }
    adapt_zeppelin();
    if (!alarm) {
        const int32_t now = hour >= 19 && hour <= 23 ? Evening : hour >= 6 && hour <= 9 ? Morning : Daytime;
        if (now == Daytime) change_music_at_once() = false;
        else if (wanted_city_music() != now) change_music_at_once() = true;
        wanted_city_music() = now;
    }
    if (const int32_t wanted = wanted_city_music(); wanted != city_music()) {
        if (wanted == Alarm) play_city_music(wanted);
        else if (change_music_at_once()) { play_city_music(wanted); change_music_at_once() = false; }
        else if (city_visits_without_music() == 3) play_city_music(wanted);
        city_music() = wanted;
    }
    if (until_traffic() > 0) --until_traffic();
    else play_traffic(hour, minute);
}
void Sound::play_traffic(int32_t hour, int32_t minute) {
    const Traffic* next = std::begin(kTraffic) + 1;
    while (next != std::end(kTraffic) && !(hour >= next[-1].from_hour && hour < next->from_hour)) ++next;
    const Traffic& now = next[-1];
    const bool over_midnight = next == std::end(kTraffic);
    if (over_midnight) next = std::begin(kTraffic);
    constexpr int kDay = 24;
    const double span = next->from_hour - now.from_hour + (over_midnight ? kDay : 0);
    const double passed = std::min(minute * double(1.0f / 60), 1.0) + hour - now.from_hour;
    traffic_volume() = float(std::min((double(next->volume) - now.volume) * passed / span + now.volume, 1.0));
    until_traffic() = truncate((next->pause - now.pause) * passed / span) + now.pause;
    const char* const file = kTrafficFiles[random(0, int32_t(std::size(kTrafficFiles)) - 1)];
    play_file(FileName("Sfx\\%s", file), Volume::Effects, float(double(traffic_volume()) * height_volume()), city_group());
}

// ---- the adviser, missions and lessons --------------------------------------------------------------------------------------
void Sound::close_statement() {
    output().close_stream(statement_stream());
    statement_stream() = 0;
    statement() = Statement::None;
}
void Sound::stop_statement() {
    if (!on()) return;
    const Locked locked(lock());
    if (statement_stream()) close_statement();
}
void Sound::play_statement(int32_t number) {
    if (!on()) return;
    const Locked locked(lock());
    if (no_statements() || number == -1 || stream_plays(statement_stream())) return;
    close_statement();
    statement_stream() = start_stream(FileName("Speech\\Statements_%02d.wav", number), Volume::Speech, false, 0, false);
    if (statement_stream()) statement() = Statement::Adviser;
}
// Every four hours, about the first restaurant that has a problem.
void Sound::advise() {
    if (!on() || no_statements() || !has_game() || game().clock().hour % 4) return;
    constexpr int32_t kSomethingElseMissing = 0x10, kDirty = 10;
    enum : int32_t { Clean = 8, BuyEquipment = 27, HireStaff = 28, IngredientsSoldOut = 29, MakePizza = 30, SomethingElse = 31, ChooseSupplier = 32 };
    Company& own = *game().company(game().own_company());
    for (int32_t i = 0, n = own.restaurants().live; i < n; ++i) {
        Restaurant& r = *own.restaurants().at<Restaurant>(i);
        const int32_t w = r.warnings();
        if (w & Restaurant::StaffMissing) return play_statement(HireStaff);
        if (w & Restaurant::EquipmentMissing) return play_statement(BuyEquipment);
        if (w & Restaurant::PizzaMissing) return play_statement(MakePizza);
        if (w & kSomethingElseMissing) return play_statement(SomethingElse);
        if (r.sold_out_told()) return play_statement(IngredientsSoldOut);
        if (r.cleanliness() < kDirty) return play_statement(Clean);
    }
    for (int32_t i = 0, n = own.warehouses().live; i < n; ++i)
        if (own.warehouses().at<Warehouse>(i)->supplier() == Warehouse::kNone) return play_statement(ChooseSupplier);
}
// Mission 0 only has a beginning. The files are 1 for it, and then 2n for the beginning and 2n + 1 for the end of mission n.
void Sound::tell_mission(int32_t mission, bool result) {
    if (!on() || mission < 0 || mission > 9) return;
    const Locked locked(lock());
    int32_t file = mission * 2 + 1;
    if (result && (mission == 0 || file == mission_told())) return;
    if (!result && mission > 0) --file;
    if (statement_stream()) close_statement();
    statement_stream() = start_stream(FileName("Speech\\Missionen_%02d.wav", file), Volume::Speech, false, 0, false);
    if (!statement_stream()) return;
    statement() = Statement::Mission;
    mission_told() = file;
}
void Sound::stop_mission() {
    if (!on()) return;
    const Locked locked(lock());
    if (statement_stream() && statement() == Statement::Mission) close_statement();
}
// A step is explained once and then remembered from time to time with other words.
void Sound::tell_tutorial(int32_t step, bool remind, bool active) {
    constexpr int32_t kPause = 30;
    if (!on() || step > 9) return;
    const Locked locked(lock());
    if (!active) { tutorial_told() = -1; return; }
    if (remind) {
        if (statement() == Statement::Tutorial && stream_plays(statement_stream())) return;
        if (until_reminder()) { --until_reminder(); return; }
    } else if (step == tutorial_told()) return;
    until_reminder() = kPause;
    if (statement_stream()) close_statement();
    statement_stream() = start_stream(FileName("Speech\\Tutorial_%02d.wav", step * 2 + (remind ? 2 : 1)), Volume::Speech, false, 0, false);
    if (statement_stream()) statement() = Statement::Tutorial;
    tutorial_told() = step;
}

// ---- voices ------------------------------------------------------------------------------------------------------------------
// The name of the speaker in the files, if he belongs to the group. number receives the greeting whose turn it is.
bool Sound::choose_recording(Role speaker, int32_t* number, const char*& name, int32_t group) {
    const Voice* const v = std::ranges::find(kVoices, speaker, &Voice::speaker);
    if (v == std::end(kVoices) || (group != Anybody && group != v->group)) return false;
    name = v->name;
    if (!number) return true;
    int32_t& next = counter(v->counter);
    *number = next == 2 ? 2 : 1;
    if (v->two_greetings) next = next == 2 ? 1 : next + 1;
    return true;
}
void Sound::say(int32_t who, int32_t sentence, bool man) {
    using namespace sentence;
    if (!on()) return;
    const Role speaker = Role(who);
    const bool in_restaurant_view = game().view() == Game::RestaurantView;
    int32_t group = Staff, file = 0;
    int32_t* greeting = nullptr;
    switch (sentence) {
    case kGreeting:
        if ((speaker == Role::Celebrity || speaker == Role::CelebrityGuest) && !man) return;        // there are only recordings of men
        group = Anybody;
        greeting = &file;
        break;
    case kGoodbye:
        if (!in_restaurant_view || until_hurry() > 0) return;
        until_hurry() = 7;
        [[fallthrough]];
    case kIsExhausted: case kIsTrained: case kIsTreated: case kIsUnmotivated: case kApplies:
        file = sentence + (speaker == Role::ErrandBoy ? 2 : 1);
        break;
    case kDeliversPizza:
        if (speaker != Role::ErrandBoy) return;
        file = 2;
        break;
    case kOuch: case kLastWords: {                                                           // guards fight and die
        if (!man || !in_restaurant_view) return;
        const uint32_t sound = guard_sound(guard_of(speaker), sentence - kOuch);
        output().set_volume(sound, volume(Volume::Speech));
        output().play_once_more(sound);
        return;
    }
    case kPoliceCalled:
        if (!man || speaker != Role::Policeman) return;
        group = Armed;
        file = 2;
        break;
    case kViolationFound: case kNothingFound:
        if (!man || !in_restaurant_view || speaker != Role::Official) return;
        group = Townspeople;
        file = sentence - kViolationFound + 2;
        break;
    case kIsAngry: case kThanks:
        if (!man || speaker != Role::Mayor) return;
        group = Townspeople;
        file = sentence - kIsAngry + 2;
        break;
    case kAllDone:
        if (!man || !in_restaurant_view || (speaker != Role::Exterminator && speaker != Role::Cleaner)) return;
        group = Townspeople;
        file = 2;
        break;
    default: return;
    }
    const char* name = nullptr;
    if (!choose_recording(speaker, greeting, name, group)) return;
    const char* const directory = options().own_language ? g_ports->language() : town();
    play_file(FileName("Speech\\%s\\%s_%s_%d.wav", directory, name, man ? "m" : "w", file), Volume::Speech, 1, 0);
}
void Sound::say_in_restaurant(Restaurant* r, int32_t speaker, int32_t sentence, bool man) {
    if (on() && game().shown_restaurant().get() == r) say(speaker, sentence, man);
}
void Sound::greet(int32_t speaker, bool man) {
    if (!on() || until_greeting() >= 1) return;
    until_greeting() = 2;
    say(speaker, 0, man);
}
void Sound::play_glossary_person(int32_t entry, int32_t woman) {
    if (!on()) return;
    enum Sex : uint8_t { Either, OnlyMan };
    using enum Role;
    constexpr struct { Role speaker; int32_t sentence; Sex sex; } kPersons[] = {
        {Role(0), 0, Either}, {Role(1), 0, Either}, {Role(2), 0, Either}, {Role(3), 0, Either}, {Role(4), 0, Either}, {Role(5), 0, Either},
        {Role(6), 0, Either},
        {Role(7), 0, Either}, {CelebrityGuest, 0, Either}, {FatMan, 0, Either}, {ErrandBoy, 0, Either}, {Waiter, 0, Either}, {Cook, 0, Either},
        {Manager, 0, Either}, {Waiter, 6, Either}, {Guard, 0, OnlyMan}, {Punk, 0, Either}, {Courier, 0, Either}, {Thug, 0, OnlyMan},
        {Gangster, 0, OnlyMan}, {Policeman, 0, OnlyMan}, {Official, 0, Either}, {Mayor, 0, Either}, {FlyerBoy, 0, OnlyMan},
        {ErrandBoy, 7, OnlyMan}, {Cleaner, 0, Either}, {Exterminator, 0, Either},
    };
    constexpr int32_t kVermin[] = {44, 33, 34};                                     // rat, woodworm, cockroach
    constexpr int32_t kPeople = std::size(kPersons);
    if (entry < 0 || entry >= kPeople + int32_t(std::size(kVermin))) return;
    if (entry >= kPeople) return play_once_more(kVermin[entry - kPeople]);
    const auto& p = kPersons[entry];
    const Role speaker = p.speaker == CelebrityGuest && woman ? Role(5) : p.speaker; // there is no recording of a famous woman
    say(int32_t(speaker), p.sentence, p.sex == OnlyMan || !woman);
}
} // namespace pc2::sim
