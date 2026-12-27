#pragma once
#include <array>
#include "sim/lock.h"
#include "sim/object.h"

namespace pc2::sim {
struct Restaurant;
enum class Role : int32_t;

// What people say: the sentence of say(). A number is not the same for everybody, and most people know only a few.
namespace sentence {
enum : int32_t {
    kGreeting, kIsExhausted, kIsTrained, kIsTreated, kIsUnmotivated, kGoodbye, kApplies, kDeliversPizza,        // staff
    kOuch, kLastWords, kPoliceCalled, kViolationFound, kNothingFound, kIsAngry, kThanks, kAllDone,              // guards, police, officials, the mayor, cleaners
};
} // namespace sentence

// Loudness is a number from 0 to kFullVolume.
constexpr uint32_t kFullVolume = 10'000;

// The user's choice, as it is stored.
struct SoundOptions {
    uint8_t unused_00;                  // stored, but nobody looks at it
    bool own_language;                  // guards and guests speak the user's language, otherwise that of the town
    uint8_t unused[2];
    uint32_t effects;                   // also limits the other two
    uint32_t music, speech;
    void repair();                      // impossible values
};
static_assert(sizeof(SoundOptions) == 16);

// What plays the files. Short sounds stay in memory, streams are read while they play. Both are numbers; 0: none, which every
// function accepts and ignores. File names are those of the game's sound archive.
class SoundOutput {
public:
    virtual bool open() = 0;                                            // false: no sound
    virtual void close() = 0;                                           // also ends everything that plays
    virtual uint32_t create_group() = 0;                                // sounds that are made louder or stopped together

    virtual uint32_t load(const char* file) = 0;                        // 0: no such file
    virtual void unload(uint32_t sound) = 0;
    virtual void add_sound(uint32_t group, uint32_t sound) = 0;
    virtual void set_volume(uint32_t sound, uint32_t volume) = 0;       // more than kFullVolume changes nothing
    virtual void restart(uint32_t sound, bool repeat) = 0;              // from the beginning, even if it plays
    virtual void play_once_more(uint32_t sound) = 0;                    // together with those that still play
    virtual void stop(uint32_t sound) = 0;
    virtual bool plays(uint32_t sound) = 0;

    virtual uint32_t open_stream(const char* file) = 0;                 // files after each other, with commas between. A missing file is only silent
    virtual void close_stream(uint32_t stream) = 0;
    virtual void add_stream(uint32_t group, uint32_t stream) = 0;
    virtual void set_stream_volume(uint32_t stream, uint32_t volume) = 0;
    virtual void set_position(uint32_t stream, uint32_t sample) = 0;
    virtual uint32_t position(uint32_t stream) = 0;
    virtual void fade_in(uint32_t stream, float seconds) = 0;           // from silence to its volume
    virtual void play(uint32_t stream, bool repeat) = 0;
    virtual void play_and_close(uint32_t stream) = 0;                   // the number is not valid any more
    virtual bool stream_plays(uint32_t stream) = 0;

    virtual void set_group_volume(uint32_t group, uint32_t volume) = 0;
    virtual void stop_group(uint32_t group) = 0;
protected:
    ~SoundOutput() = default;
};
// What else the sounds of the game need.
class SoundPorts {
public:
    virtual SoundOutput& output() = 0;
    virtual SoundOptions& options() = 0;
    virtual const char* language() = 0;                                 // directory of the user's language, "deu"
    virtual uint32_t time_ms() = 0;
protected:
    ~SoundPorts() = default;
};
void set_sound_ports(SoundPorts&);

enum class Volume : int32_t { Effects = 1, Music = 2, Speech = 3 };     // sliders of the options

// Sounds that are always in memory. Only those that the rules below name are listed; others are chosen by number.
enum class Effect : int32_t {
    MessageArrives = 22, Zeppelin = 23, CityGround = 24, RestaurantSilence = 25, RestaurantAmbience = 26,
    PeopleCry = 37, PeopleSmellSomething = 38, PeopleSeeVermin = 39,
    Cooking = 50                                                        // 50 in a call means: unless it plays already
};
constexpr int kEffects = 52;

// The sounds, the music and the voices of the game.
struct Sound : Object {
    enum class Statement : int32_t { None = 0, Tutorial = 1, Adviser = 2, Mission = 3 };
    enum class Voices : int32_t { None = 0, OwnLanguage = 1, OfTown = 2 };
    static constexpr int kMusic = 12, kGuards = 4, kCounters = 26;
    // Numbers above those of the music files belong to the music of the city.
    enum CityMusic : int32_t { Silence = 1000, Daytime = 1001, Evening = 1002, Morning = 1003, Alarm = 1004 };

    Voices& loaded_voices() { return field<Voices>(0x00); }             // of the guards
    uint32_t& random_thread() { return field<uint32_t>(0x04); }         // the thread whose random numbers were seeded last
    uint32_t& device() { return field<uint32_t>(0x08); }                // 0: closed
    uint32_t& music_stream() { return field<uint32_t>(0x0c); }
    uint32_t& statement_stream() { return field<uint32_t>(0x10); }
    Statement& statement() { return field<Statement>(0x14); }
    int32_t& wanted_city_music() { return field<int32_t>(0x18); }
    int32_t& city_music() { return field<int32_t>(0x1c); }
    uint32_t& sample_stream() { return field<uint32_t>(0x20); }         // speech that is heard while its slider moves
    uint32_t& effect(int32_t number) { return field<uint32_t>(0x24 + size_t(number) * 4); }
    uint32_t& effect(Effect e) { return effect(int32_t(e)); }
    uint32_t& restaurant_group() { return field<uint32_t>(0xf4); }
    uint32_t& city_group() { return field<uint32_t>(0xf8); }
    bool& on() { return field<bool>(0xfc); }
    bool& opened() { return field<bool>(0xfd); }
    bool& language_changed() { return field<bool>(0xfe); }
    bool& sample_is_own() { return field<bool>(0xff); }                 // not a statement that was playing anyway
    bool& no_statements() { return field<bool>(0x100); }
    int32_t& tested_volume() { return field<int32_t>(0x104); }          // a Volume while its slider is held
    int32_t& music() { return field<int32_t>(0x108); }                  // number of the file or CityMusic; -1: silence
    uint32_t* music_positions() { return &field<uint32_t>(0x10c); }     // where each goes on next time
    uint32_t& alarm_position() { return field<uint32_t>(0x13c); }
    bool& zeppelin_plays() { return field<bool>(0x140); }
    int32_t& city_visits_without_music() { return field<int32_t>(0x144); }
    float& traffic_volume() { return field<float>(0x148); }
    int32_t& until_traffic() { return field<int32_t>(0x14c); }          // calls of tick()
    int32_t& alarm_left() { return field<int32_t>(0x150); }
    int32_t& until_hurry() { return field<int32_t>(0x154); }            // sentence 5 again
    int32_t& until_greeting() { return field<int32_t>(0x158); }
    int32_t& until_disgust() { return field<int32_t>(0x15c); }
    int32_t& mission_told() { return field<int32_t>(0x160); }           // number of the file
    int32_t& tutorial_told() { return field<int32_t>(0x164); }
    bool& change_music_at_once() { return field<bool>(0x168); }
    bool& in_city() { return field<bool>(0x169); }
    bool& in_restaurant() { return field<bool>(0x16a); }
    int32_t& until_reminder() { return field<int32_t>(0x16c); }
    float& height_volume() { return field<float>(0x170); }              // the higher the view, the quieter the city
    char* town() { return &field<char>(0x174); }                        // short name: "ber"
    Lock& lock() { return field<Lock>(0x178); }
    uint32_t& volume(Volume v) { return field<uint32_t>(0x1cc + size_t(v) * 4); }
    int32_t& counter(int32_t number) { return field<int32_t>(0x1dc + size_t(number) * 4); } // which of two recordings is next
    uint32_t& guard_sound(int32_t guard, int32_t which) { return field<uint32_t>(0x244 + size_t(guard * 2 + which) * 4); }

    void create();
    void destroy();
    void turn(bool on);
    void set_options(const SoundOptions&);
    static void copy_options(SoundOptions& to);
    void choose_language(bool own);
    void apply_language();                                              // after choose_language()
    void enter_town();

    // The three sliders. While one is held, something is played.
    void begin_volume_test(Volume);
    void change_tested_volume(uint32_t);
    void end_volume_test();

    void choose_music();                                                // for the view that is shown now
    void stop_music();
    void play_alarm_music();
    void play_city_music(int32_t);                                      // CityMusic

    void play(int32_t effect);                                          // negative: nothing
    void play_message(int32_t kind);
    void play_in_restaurant(Restaurant*, int32_t effect);
    void play_once_more(int32_t effect);
    void play_in_shown_city(int32_t effect);
    void play_siren();
    void play_building(int32_t kind, int32_t size);
    void play_town_building(int32_t town);                              // the one that only this town has
    void play_glossary_building(int32_t entry);
    void play_glossary_house(int32_t entry);

    void enter_restaurant(Restaurant*);
    void change_restaurant(Restaurant*);
    void leave_restaurant();
    void adapt_ambience(Restaurant*);

    void enter_city();
    void set_height(int32_t);                                           // of the view: 0 to 2
    void leave_city();
    void tick(int32_t hour, int32_t minute);                            // from the clock of the game

    void play_statement(int32_t number);                                // of the adviser; -1: nothing
    void advise();                                                      // about the restaurants of the user
    void stop_statement();
    void tell_mission(int32_t mission, bool result);
    void stop_mission();
    void tell_tutorial(int32_t step, bool remind, bool active);

    void say(int32_t speaker, int32_t sentence, bool man);
    void say_in_restaurant(Restaurant*, int32_t speaker, int32_t sentence, bool man);
    void greet(int32_t speaker, bool man);
    void play_glossary_person(int32_t entry, int32_t woman);

    int32_t random(int32_t low, int32_t high);                          // both included
private:
    uint32_t scaled(uint32_t option) const;
    bool set_volume(Volume, uint32_t);
    bool stream_plays(uint32_t stream);
    void restart(uint32_t sound, bool repeat, float share);
    void start_once_more(uint32_t sound);
    void play_file(const char* file, Volume, float share, uint32_t group);
    uint32_t start_stream(const char* file, Volume, bool repeat, uint32_t position, bool fade);
    void close_statement();
    void load_effects();
    void load_guards();
    void stop_zeppelin();
    void adapt_zeppelin();
    void change_ambience(Restaurant*);
    void play_traffic(int32_t hour, int32_t minute);
    bool choose_recording(Role speaker, int32_t* number, const char*& name, int32_t group);
};
} // namespace pc2::sim
