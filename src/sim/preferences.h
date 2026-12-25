#pragma once
#include <cstddef>
#include <cstdint>

namespace pc2::sim {
struct SoundOptions;

// What the player chose last, as it is stored: offered again at the next start.
struct Preferences {
    static constexpr int32_t kVersion = 1006, kNever = -1;
    static constexpr int kCompanies = 6;
    int32_t version;
    int32_t unknown_004[2];
    int32_t difficulty;                                 // as in GameSettings, like all that has the same name there
    char company_name[64], player_name[64];             // empty: the game proposes one
    int32_t sex;
    int32_t portrait[4];                                // numbers of its parts
    int32_t talents[6];
    int32_t has_missions;
    int32_t rivals_have_restaurants, has_start_headquarters, has_most_headquarters;
    int32_t start_headquarters, most_headquarters;
    int32_t start_cash[kCompanies];
    int32_t free_points[kCompanies];                    // for the talents of their managers
    int32_t takes_part[kCompanies];
    char town[4];                                       // its short name
    int32_t population, play_time;
    int32_t goals[3];
    int32_t detail;                                     // SpriteLibrary::detail()
    int32_t unknown_138[4];
    int32_t minutes_between_saves;                      // automatic ones; kNever
    int32_t minutes_since_save;
    int32_t kept_saves, next_save;                      // automatic saves take turns in so many files
    float brightness;
    int32_t unknown_15c[2];

    void read();                                        // or what the game proposes at its first start
    void store();
};
static_assert(sizeof(Preferences) == 0x164 && offsetof(Preferences, talents) == 0xa4 && offsetof(Preferences, takes_part) == 0x104 && offsetof(Preferences, detail) == 0x134
              && offsetof(Preferences, brightness) == 0x158);

// Where they are stored.
class PreferencesPorts {
public:
    // Values that outlive the program. read: at most so many bytes; false when there is no such value.
    virtual bool read_value(const char* name, void* to, uint32_t bytes) = 0;
    virtual void store_value(const char* name, const void* from, uint32_t bytes) = 0;
    virtual SoundOptions& sound_options() = 0;
    virtual int32_t portrait_pictures(int32_t part) = 0;            // how many there are
protected:
    ~PreferencesPorts() = default;
};
void set_preferences_ports(PreferencesPorts&);
} // namespace pc2::sim
