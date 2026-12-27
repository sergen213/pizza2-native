#include "sim/city_file.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include "sim/archives.h"
#include "sim/city_work_ports.h"
#include "sim/host.h"

namespace pc2::sim {
namespace {
// A line has a word and its values, separated by blanks and commas. Lines that begin with a backslash or have a slash as second
// character are comments.
class Line {
public:
    explicit Line(const char* text) : at_(text) {}
    void word(char* to, size_t size) {
        skip_blanks();
        if (*at_ == '"') {
            // The position stays at the quotation mark. No line has anything behind such a text.
            const char* const begin = at_ + 1;
            const size_t length = std::min(std::strcspn(begin, "\""), size - 1);
            std::memcpy(to, begin, length);
            to[length] = 0;
            return;
        }
        const size_t length = std::strcspn(at_, " \t,");
        std::memcpy(to, at_, std::min(length, size - 1));
        to[std::min(length, size - 1)] = 0;
        at_ += length;
    }
    int32_t number() {
        skip_blanks();
        const bool negative = *at_ == '-';
        if (*at_ == '-' || *at_ == '+') ++at_;
        skip_blanks();
        const int32_t value = int32_t(std::strtol(at_, nullptr, 10));
        while (*at_ >= '0' && *at_ <= '9') ++at_;
        ++at_;
        return negative ? -value : value;
    }
private:
    void skip_blanks() { at_ += std::strspn(at_, " \t,"); }
    const char* at_;
};

struct Word {
    const char* name;
    enum Kind { Text, Percent, Number, Branch } kind;
    size_t offset;
    int count = 1;
};
#define AT(field) offsetof(CityFile, field)
constexpr Word kWords[] = {
    {"NAME", Word::Text, AT(name)}, {"SHORT", Word::Text, AT(short_name)}, {"LAND", Word::Text, AT(country)},
    {"MIETEN", Word::Percent, AT(rents)}, {"GEDULT", Word::Percent, AT(patience)}, {"KAUFPREIS", Word::Percent, AT(prices)},
    {"EINKOMMEN", Word::Percent, AT(income)}, {"QUALITAET", Word::Percent, AT(quality)}, {"KOMFORT", Word::Percent, AT(comfort)},
    {"KLIMA", Word::Number, AT(noon_temperature), 4}, {"BEVOELKERUNG", Word::Number, AT(population)},
    {"RATTE", Word::Number, AT(rat_price)}, {"KAKERLAKE", Word::Number, AT(cockroach_price)}, {"STINKBOMBE", Word::Number, AT(stink_bomb_price)},
    {"PUNK", Word::Number, AT(punk_price)}, {"GRAFFITI", Word::Number, AT(graffiti_price)},
    {"VOLK", Word::Number, AT(share), 8}, {"BESUCHER", Word::Number, AT(event_goers), 8}, {"GESCHMACK", Word::Number, AT(trend), 6},
    {"BESONDERHEIT", Word::Number, AT(special)}, {"SCHWIERIGKEITGRAD", Word::Number, AT(difficulty)}, {"POLIZEIANZAHL", Word::Number, AT(police_count)},
    {"SPIELZEIT", Word::Number, AT(play_time)}, {"ZIELE", Word::Number, AT(goals), 3}, {"STARTHQ", Word::Number, AT(start_headquarters)},
    {"MAXHQ", Word::Number, AT(most_headquarters)}, {"STARTGELD", Word::Number, AT(start_money)}, {"GEGNERANZAHL", Word::Number, AT(rival_count)},
    {"GEGNER_STARTHQ", Word::Number, AT(rival_start_headquarters)}, {"GEGNER_MAXHQ", Word::Number, AT(rival_most_headquarters)},
    {"SCHLAGER", Word::Number, AT(music_taste[0]), 8}, {"KLASSIK", Word::Number, AT(music_taste[1]), 8}, {"ITALO", Word::Number, AT(music_taste[2]), 8},
    {"TECHNO", Word::Number, AT(music_taste[3]), 8}, {"ROCK", Word::Number, AT(music_taste[4]), 8}, {"MARSCH", Word::Number, AT(music_taste[5]), 8},
    {"JAZZ", Word::Number, AT(music_taste[6]), 8}, {"MEDITATIV", Word::Number, AT(music_taste[7]), 8}, {"RADIO", Word::Number, AT(music_taste[8]), 8},
    {"EINFACH", Word::Number, AT(simple_taste), 8}, {"MODERN", Word::Number, AT(modern_taste), 8}, {"RUSTIKAL", Word::Number, AT(rustic_taste), 8},
    {"EDEL", Word::Number, AT(noble_taste), 8}, {"GEMUESE", Word::Number, AT(kind_taste[0]), 8}, {"KAESE", Word::Number, AT(kind_taste[1]), 8},
    {"FLEISCH", Word::Number, AT(kind_taste[2]), 8}, {"FISCH", Word::Number, AT(kind_taste[3]), 8}, {"OBST", Word::Number, AT(kind_taste[4]), 8},
    {"GEWUERZ", Word::Number, AT(kind_taste[5]), 8}, {"BRIEFING", Word::Text, AT(briefing)}, {"DEBRIEFING", Word::Text, AT(debriefing)},
    {"FILIALEN", Word::Branch, AT(branches)},
};
#undef AT
} // namespace

void read_city_file(CityFile& to, LineReader& from) {
    std::memset(&to, 0, sizeof to);
    char text[LineReader::kLongestLine];
    while (from.next_line(text)) {
        Line line(text);
        char name[64];
        line.word(name, sizeof name);
        if (name[0] == '\\' || name[1] == '/' || !name[0]) continue;
        for (char& c : name) if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
        const Word* const word = std::ranges::find_if(kWords, [&](const Word& w) { return !std::strcmp(w.name, name); });
        if (word == std::end(kWords)) { from.report_unknown_word(name); continue; }
        std::byte* const field = reinterpret_cast<std::byte*>(&to) + word->offset;
        switch (word->kind) {
        case Word::Text:
            line.word(reinterpret_cast<char*>(field), sizeof to.briefing);
            break;
        case Word::Percent: // of 50
            for (int i = 0; i < word->count; ++i) reinterpret_cast<float*>(field)[i] = float(line.number() * double(0.02f));
            break;
        case Word::Number:
            for (int i = 0; i < word->count; ++i) reinterpret_cast<int32_t*>(field)[i] = line.number();
            break;
        case Word::Branch: {
            CityFile::Branch& b = to.branches[to.branch_count++];
            b.company = line.number();
            b.size = line.number();
            b.interior = line.number();
            b.is_built = line.number() == 1;
            break;
        }
        }
    }
    to.difficulty = to.difficulty * 11 / 100;
}

CityFile* load_city_file(Archives& archives, const char* name) {
    OpenFile* const file = archives.open(name);
    if (!file) return nullptr;
    struct Lines final : LineReader {
        Lines(Archives& a, OpenFile& f) : archives(a), file(f) {}
        bool next_line(char (&line)[kLongestLine]) override { return archives.read_line(line, kLongestLine, file) != Archives::kNone; }
        void report_unknown_word(const char* word) override { city_work_ports().report_unknown_word(word); }
        Archives& archives;
        OpenFile& file;
    } lines(archives, *file);
    CityFile read;
    read_city_file(read, lines);
    archives.close(*file);
    return new (host().allocate(sizeof read)) CityFile(read);
}
} // namespace pc2::sim
