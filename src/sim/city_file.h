#pragma once
#include <cstddef>
#include <cstdint>
#include "sim/person.h"

namespace pc2::sim {
// Kinds of furniture. The order of the numbers used by the computer players and by fashion is not the order in the city's file.
enum class Style : int32_t { Simple = 0, Rustic = 1, Modern = 2, Noble = 3 };

// A city's text file (daten\*.txt), as the game keeps it. It is part of City, and of every saved game.
struct CityFile {
    using ByGroup = int32_t[kGuestGroups];
    char name[32], country[32], short_name[4];
    int32_t population;
    ByGroup share;                              // of each group of guests in the population
    ByGroup event_goers;                        // percent of the group that go to an event for them
    float rents, patience, prices, income, quality, comfort;
    int32_t noon_temperature[4];                // by quarter of the year
    int32_t rat_price, cockroach_price, stink_bomb_price, punk_price, graffiti_price;
    int32_t trend[6];                           // by kind of ingredient: 1 = in fashion, -1 = out of fashion
    ByGroup music_taste[9];
    ByGroup simple_taste, modern_taste, rustic_taste, noble_taste; // for furniture, percent
    ByGroup kind_taste[6];                      // for kinds of ingredients: -1, 0, 1
    int32_t special;
    int32_t difficulty;                         // the file has percent, this is 0..11
    int32_t police_count;
    int32_t play_time;
    int32_t goals[3];
    int32_t start_headquarters, most_headquarters;
    int32_t branch_count;
    struct Branch { int32_t company, size, interior, is_built; } branches[10]; // that exist when the game begins
    int32_t start_money;
    int32_t rival_count;
    int32_t unused_40c;                         // no word of the file sets it
    int32_t rival_start_headquarters, rival_most_headquarters;
    char briefing[1024], debriefing[1024];

    ByGroup& style_taste(Style s) {
        switch (s) {
        case Style::Simple: return simple_taste;
        case Style::Rustic: return rustic_taste;
        case Style::Modern: return modern_taste;
        case Style::Noble: break;
        }
        return noble_taste;
    }
};
static_assert(offsetof(CityFile, population) == 0x44 && offsetof(CityFile, rents) == 0x88 && offsetof(CityFile, trend) == 0xc4 &&
              offsetof(CityFile, simple_taste) == 0x1fc && offsetof(CityFile, kind_taste) == 0x27c && offsetof(CityFile, difficulty) == 0x340 &&
              offsetof(CityFile, branch_count) == 0x360 && offsetof(CityFile, start_money) == 0x404 && offsetof(CityFile, briefing) == 0x418
              && sizeof(CityFile) == 0xc18);

class LineReader {
public:
    static constexpr uint32_t kLongestLine = 0x400;
    virtual bool next_line(char (&line)[kLongestLine]) = 0;
    virtual void report_unknown_word(const char*) = 0;
protected:
    ~LineReader() = default;
};
struct Archives;
void read_city_file(CityFile& to, LineReader& from);
CityFile* load_city_file(Archives&, const char* name);       // on the heap; nullptr: there is no such file
} // namespace pc2::sim
