#pragma once
#include <cstddef>
#include <cstdint>

namespace pc2::sim {
// Who leads a company of a new game.
struct CompanyChoice {
    char player_name[64], company_name[64];
    int32_t money;                                  // of rivals: percent of the usual sum
    int32_t more_talent;                            // of rivals: points that are added by chance; negative: taken away
    int32_t talents[6];                             // by Talent
    int32_t look;                                   // 0: a man
    int32_t portrait[4];                            // by Portraits::Part
    int32_t logo, colour;
    int32_t takes_part;
};
static_assert(sizeof(CompanyChoice) == 0xc0);

// What the player chose before the game began.
struct GameSettings {
    static constexpr int32_t kCompanies = 6;        // the first one is the player's
    uint8_t free_game, padding_01[3];               // 0: mission or campaign
    int32_t difficulty;                             // 1..5
    int32_t population;
    int32_t play_time;
    int32_t start_headquarters;
    uint8_t has_start_headquarters, padding_15[3];
    int32_t most_headquarters;
    uint8_t has_most_headquarters, rivals_have_restaurants, has_missions, padding_1f;
    int32_t mission;                                // of the campaign; 0: the first
    char city[4];                                   // "ber"
    int32_t goals[3];
    char saved_game[260];                           // that is loaded instead; kLoaded afterwards. Empty: a new game
    CompanyChoice companies[kCompanies];

    static constexpr const char* kLoaded = "geladen";
};
static_assert(offsetof(GameSettings, most_headquarters) == 0x18 && offsetof(GameSettings, goals) == 0x28 && offsetof(GameSettings, companies) == 0x138);
static_assert(sizeof(GameSettings) == 0x5b8);

// What the program remembers from one time to the next.
struct UserOptions {
    static constexpr uint32_t kVersion = 1006;
    static constexpr int32_t kRivals = 6;           // one more than there are
    uint32_t version;
    // The last player
    int32_t colour, logo;
    int32_t difficulty;                             // of the last free game
    char company_name[64], player_name[64];
    int32_t look;
    int32_t portrait[4];                            // by Portraits::Part
    int32_t talents[6];
    // The last free game
    int32_t has_missions, rivals_have_restaurants, has_start_headquarters, has_most_headquarters, start_headquarters, most_headquarters;
    int32_t rival_money[kRivals], rival_talent[kRivals], rival_takes_part[kRivals];
    char city[4];
    int32_t population;
    int32_t play_time;
    int32_t goals[3];
    // The program
    int32_t map_detail;                             // which animations the maps show: SpriteLibrary::detail()
    int32_t unused_138[4];                          // no code touches them, but they are stored
    int32_t autosave_minutes, minutes_since_save;
    int32_t autosave_files, next_autosave;          // they take turns
    float brightness;                               // of the nights
    int32_t small_map_is_plain;                        // see Game::small_map_is_plain()
    int32_t drags_backwards;                        // the map: it moves with the mouse, as if the user held the paper and not the view

    void set_defaults();                            // for the first time
};
static_assert(offsetof(UserOptions, look) == 0x90 && offsetof(UserOptions, has_missions) == 0xbc && offsetof(UserOptions, rival_money) == 0xd4
    && offsetof(UserOptions, city) == 0x11c);
static_assert(offsetof(UserOptions, map_detail) == 0x134 && offsetof(UserOptions, autosave_minutes) == 0x148 && sizeof(UserOptions) == 0x164);
} // namespace pc2::sim
