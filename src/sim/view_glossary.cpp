// The glossary: the buildings of a company, the other houses, people and the signs on the map.
#include <algorithm>
#include <cstdio>
#include "sim/building.h"
#include "sim/city.h"
#include "sim/person.h"
#include "sim/text_numbers.h"
#include "sim/view_pages_town.h"
#include "sim/view_town_internal.h"

namespace pc2::sim {
namespace {
enum { kFirstLine = 1001, kScrollBar = 1014, kBuildings, kHouses, kPersons, kIcons, kName = 1021, kText, kFirstLineText = 1055, kFirstRating = 1070,
    kRatingBeside = 1087, kRatingBelow = 1206, kHelp = 8000 };
constexpr int32_t kRows = 13, kOthers = 16;                 // hidden places for ratings
constexpr int32_t kRatings = 50'000;                        // ids of new pictures
constexpr int32_t kZones = 8;                               // of a day; people plan a place for each

void show_page(Game& g, int32_t button) {
    constexpr int32_t kPages[] = {kPersons, kHouses, kBuildings, kIcons}; // by Game::glossary_topic()
    g.glossary_topic() = int32_t(std::find(std::begin(kPages), std::end(kPages), button) - std::begin(kPages));
    tell_main_window(g, kOtherStatistics);
}
bool is_page(int32_t id) { return id >= kBuildings && id <= kIcons; }
void show_help(Game& g) { help(g, "sk_glossar.txt", text_id::kGlossary); }
void mark_line(gui::Window& w, int32_t entry) { for (int32_t i = 0; i < kRows; ++i) w.press(kFirstLine + i, i == entry); }
void group_pages(gui::Window& w, int32_t own) {
    one_down(w, {kPersons, kHouses, kBuildings, kIcons});
    w.press(own, true);
}
// Lists longer than the page
void show_lines(gui::Window& w, TownViewState::Table& t, int32_t first, int32_t names) {
    for (int32_t i = 0; i < kRows; ++i) {
        w.press(kFirstLine + i, first + i == t.entry);
        show_phrase(w, kFirstLineText + i, names + first + i);
    }
}
void open_table(gui::Window& w, TownViewState::Table& t, int32_t own_button, int32_t hidden_lines) {
    int32_t x, y, other_x, other_y;
    place_of(w, kFirstRating, x, y);
    place_of(w, kRatingBeside, other_x, other_y);
    t.step_x = other_x - x;
    place_of(w, kRatingBelow, other_x, other_y);
    t.step_y = other_y - y;
    group_pages(w, own_button);
    set_slider(w, kScrollBar, hidden_lines, t.first);
    hide_range(w, kFirstRating + 1, kFirstRating + 1 + kOthers);
}
void on_table_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value, TownViewState::Table& t, int32_t own_button, int32_t names,
    void (*show_entry)(gui::Window&)) {
    Game& g = game();
    if (note == gui::Note::Button) {
        if (g.dialog()) close_dialog(g);
        if (id == kHelp) show_help(g);
        else if (is_page(id) && id != own_button) show_page(g, id);
        else if (id >= kFirstLine && id < kFirstLine + kRows) {
            const int32_t entry = t.first + id - kFirstLine;
            if (t.entry == entry) return mark_line(w, entry - t.first);
            t.entry = entry;
            show_entry(w);
        }
    } else if (id == kScrollBar && (note == gui::Note::Slider || note == gui::Note::SliderChanged)) {
        t.first = int32_t(value);
        if (note == gui::Note::SliderChanged) show_lines(w, t, t.first, names);
    }
}
// A picture for every percentage, in a table with the steps of the page.
void add_rating(gui::Window& w, const TownViewState::Table& t, int32_t id, int32_t left, int32_t top, int32_t column, int32_t row, const char* format,
    int32_t percent) {
    constexpr int32_t kSteps = 16;
    char file[256];
    std::snprintf(file, sizeof file, format, (percent * kSteps + 50) / 100);
    w.add_picture(id, left + t.step_x * column, top + t.step_y * row, file);
}
int32_t percent_of(int32_t part, int32_t all) { return (all / 2 + part * 100) / all; }
constexpr const char* kSmallRating = "BEWERTUNG__%02d.spr";
} // namespace

// ---- buildings of a company --------------------------------------------------------------------------------------------------------------
namespace {
struct BuildingInfo {
    const char* film;
    int32_t kind;                                           // name
    int32_t rent, price, hours;                             // of the building
    int32_t upkeep;                                         // 0: by rent or price
    int32_t extension_price, extension_hours;               // 0: it is not reached by extending
    int32_t ovens, places, information;                     // places for furniture
};
constexpr BuildingInfo kBuildingInfo[] = {
    {"stat_pizz_a", 0, 300, 5000, 2, 0, 0, 0, 2, 12, 3}, {"stat_pizz_b", 0, 600, 0, 0, 0, 2000, 2, 3, 14, 4},
    {"stat_pizz_c", 0, 1200, 0, 0, 0, 3000, 2, 4, 22, 5},
    {"stat_lager_a", 1, 200, 4000, 3, 0, 0, 0, 0, 36, 0}, {"stat_lager_b", 1, 400, 0, 0, 0, 1000, 3, 0, 51, 1},
    {"stat_lager_c", 1, 800, 0, 0, 0, 2000, 3, 0, 66, 2},
    {"stat_hq_a", 3, 0, 3000, 4, 0, 0, 0, 0, 0, 7}, {"stat_hq_b", 3, 0, 0, 0, 0, 20000, 4, 0, 0, 8}, {"stat_hq_c", 3, 0, 0, 0, 0, 30000, 4, 0, 0, 9},
    {"stat_hq_d", 3, 0, 0, 0, 0, 40000, 4, 0, 0, 10}, {"stat_hq_e", 3, 0, 0, 0, 0, 50000, 4, 0, 0, 11}, {"stat_hq_f", 3, 0, 0, 0, 0, 60000, 4, 0, 0, 12},
    {"stat_polizei", 2, 0, 6000, 5, 1000, 0, 0, 0, 0, 6}};
constexpr int32_t kBuildingNames = 1212;                    // phrases

void show_building_entry(gui::Window& w) {
    enum { kFilm = 1019, kRent = 1034, kPrice, kHours, kUpkeep, kExtensionPrice, kExtensionHours, kOvens, kStock, kInformation = 8004 };
    constexpr int32_t kKinds = 1225, kInformations = 1229, kHour = 55, kNone = 118, kKilograms = 119, kOven = 120; // phrases
    constexpr int32_t kStockOfPlace = 200;                  // kg
    Game& g = game();
    const int32_t entry = town_view_state().building;
    const BuildingInfo& b = kBuildingInfo[entry];
    mark_line(w, entry);
    play_film(w, kFilm, b.film);
    window_ports().sound().play_glossary_house(entry);
    show_phrase(w, kName, kBuildingNames + entry);
    show_phrase(w, kText, kKinds + b.kind);
    show_phrase(w, kInformation, kInformations + b.information);
    const double rents = g.played_city().file().rents, prices = g.played_city().file().prices;
    const double upkeep = b.rent ? b.rent * rents : (b.price ? b.price : b.extension_price) * prices;
    if (b.rent) show_price(w, kRent, truncate(b.rent * rents));
    else show_phrase(w, kRent, kNothing);
    if (b.price) {
        show_price(w, kPrice, truncate(b.price * prices));
        show_count(w, kHours, b.hours, kHour);
    } else for (const int32_t id : {kPrice, kHours}) show_phrase(w, id, kNothing);
    show_price(w, kUpkeep, b.upkeep ? b.upkeep : truncate(upkeep / 8));
    if (b.extension_price) {
        show_price(w, kExtensionPrice, b.extension_price);  // not by the prices of the town, as when it is paid
        show_count(w, kExtensionHours, b.extension_hours, kHour);
    } else for (const int32_t id : {kExtensionPrice, kExtensionHours}) show_phrase(w, id, kNothing);
    if (b.ovens) show_count(w, kOvens, b.ovens, kOven);
    else show_phrase(w, kOvens, kNone);
    if (b.places) show_count(w, kStock, b.places * kStockOfPlace, kKilograms);
    else show_phrase(w, kStock, kNone);
}
} // namespace
void fill_glossary_buildings(gui::Window& w) {
    group_pages(w, kBuildings);
    w.hide_now(kScrollBar);
    for (int32_t i = 0; i < kRows; ++i) show_phrase(w, kFirstLineText + i, kBuildingNames + i);
    show_building_entry(w);
}
void on_glossary_buildings_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    if (note != gui::Note::Button) return;
    Game& g = game();
    int32_t& entry = town_view_state().building;
    if (g.dialog()) close_dialog(g);
    if (id == kHelp) show_help(g);
    else if (is_page(id) && id != kBuildings) show_page(g, id);
    else if (id >= kFirstLine && id < kFirstLine + kRows) {
        if (entry == id - kFirstLine) return mark_line(w, entry);
        entry = id - kFirstLine;
        show_building_entry(w);
    }
}

// ---- other houses, with the guests who often go there ------------------------------------------------------------------------------------
namespace {
using enum BuildingType;
constexpr struct { const char* film; BuildingType type; } kHouseInfo[] = {
    {"stat_wohnhaus_b", Residence}, {"stat_schule", School}, {"stat_kaufhaus", DepartmentStore}, {"stat_kirche", Church}, {"stat_kino", Cinema},
    {"stat_spielplatz", Playground},
    {"stat_park", Pavilion}, {"stat_wohnhaus_a", OtherResidence}, {"stat_kneipe", Pub}, {"stat_uni", University}, {"stat_buero", Office},
    {"stat_fabrik", Factory}, {"stat_bank", Bank},
    {"stat_hotel", Hotel}, {"stat_stadion", Stadium}, {"stat_sonder", SpecialBuilding}, {"stat_oper", Opera}, {"stat_stadtver", Administration},
    {"stat_knast", Jail}, {"stat_lieferant", Supplier},
    {"stat_leerpizz_a", EmptyRestaurant}, {"stat_baustelle", BuildingSite}, {"stat_ruine", Ruin}};
constexpr int32_t kVisitedHouses = 17;                      // the first ones
constexpr int32_t kHouseNames = 1242, kHouseTexts = 1265;   // phrases

void count_visitors(Game& g, BuildingType type, int32_t (&percent)[kGuestGroups][kZones]) {
    int32_t people[kGuestGroups] = {};
    std::fill_n(&percent[0][0], kGuestGroups * kZones, 0);
    for (int32_t i = 0; i < g.people().live; ++i) {
        Person& p = *g.people().at<Person>(i);
        const int32_t group = int32_t(p.role());
        if (group >= kGuestGroups) continue;
        ++people[group];
        for (int32_t zone = 0; zone < kZones; ++zone) percent[group][zone] += p.plan(zone)->type() == type;
    }
    for (int32_t group = 0; group < kGuestGroups; ++group) for (int32_t& n : percent[group]) n = percent_of(n, people[group]);
}
void show_house_entry(gui::Window& w) {
    enum { kFilm = 1068 };
    Game& g = game();
    const TownViewState::Table& t = town_view_state().houses;
    mark_line(w, t.entry - t.first);
    show_phrase(w, kName, kHouseNames + t.entry);
    show_phrase(w, kText, kHouseTexts + t.entry);
    play_film(w, kFilm, kHouseInfo[t.entry].film);
    window_ports().sound().play_glossary_building(t.entry);
    for (int32_t i = 0; i < kGuestGroups * kZones; ++i) w.remove(kRatings + i);
    if (t.entry >= kVisitedHouses) return;
    int32_t x, y, percent[kGuestGroups][kZones];
    place_of(w, kFirstRating, x, y);
    count_visitors(g, kHouseInfo[t.entry].type, percent);
    for (int32_t group = 0; group < kGuestGroups; ++group) for (int32_t zone = 0; zone < kZones; ++zone)
        add_rating(w, t, kRatings + group * kZones + zone, x, y, zone, group, kSmallRating, percent[group][zone]);
}
} // namespace
void fill_glossary_houses(gui::Window& w) {
    TownViewState::Table& t = town_view_state().houses;
    open_table(w, t, kHouses, int32_t(std::size(kHouseInfo)) - kRows);
    show_lines(w, t, t.first, kHouseNames);
    show_house_entry(w);
    hide_all(w, {kFirstRating, kRatingBeside, kRatingBelow});
}
void on_glossary_houses_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    on_table_event(w, id, note, value, town_view_state().houses, kHouses, kHouseNames, show_house_entry);
}

// ---- signs ----------------------------------------------------------------------------------------------------------------------------------
namespace {
constexpr int32_t kSigns[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 61, 38, 39,
    40, 41, 42,
                              43, 44, 45, 46, 47, 49, 50, 51, 52, 53, 54, 55, 56, 57, 58, 63, 62, 60}; // animations
constexpr int32_t kSignsOfRow = 3, kSignRows = 6, kShownSigns = kSignsOfRow * kSignRows, kSignCount = int32_t(std::size(kSigns));
enum { kFirstSignButton = 1068, kFirstSign = 4000, kReason = 1024, kLargeSign = 8021 };

void start_sign(gui::Window& w, int32_t id, int32_t entry) { w.tell(id, gui::Kind::Picture, gui::Message::StartAnimation, kSigns[entry]); }
void show_signs(gui::Window& w, int32_t first_row) {
    for (int32_t i = 0; i < kShownSigns; ++i) {
        const int32_t entry = first_row * kSignsOfRow + i;
        w.press(kFirstSignButton + i, entry == town_view_state().icons.entry);
        show_all(w, {kFirstSignButton + i, kFirstSign + i}, entry < kSignCount);
        if (entry < kSignCount) start_sign(w, kFirstSign + i, entry);
    }
}
void show_sign_entry(gui::Window& w) {
    constexpr int32_t kTexts = 1348;                        // phrases: name, meaning, reason
    const int32_t entry = town_view_state().icons.entry;
    show_phrase(w, kName, kTexts + entry * 3);
    show_phrase(w, kText, kTexts + entry * 3 + 1);
    show_phrase(w, kReason, kTexts + entry * 3 + 2);
    start_sign(w, kLargeSign, entry);
}
} // namespace
void fill_glossary_icons(gui::Window& w) {
    int32_t buttons[kShownSigns];
    for (int32_t i = 0; i < kShownSigns; ++i) {
        w.set_feels_mouse(kFirstSign + i, 0);
        buttons[i] = kFirstSignButton + i;
    }
    w.add_group(gui::Group::Kind::OneDown, buttons);
    group_pages(w, kIcons);
    set_slider(w, kScrollBar, (kSignCount + kSignsOfRow - 1) / kSignsOfRow - kSignRows, town_view_state().icons.first);
    show_sign_entry(w);
    show_signs(w, town_view_state().icons.first);
}
void on_glossary_icons_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    Game& g = game();
    auto& s = town_view_state().icons;
    if (note == gui::Note::Button) {
        if (g.dialog()) close_dialog(g);
        if (id == kHelp) show_help(g);
        else if (is_page(id) && id != kIcons) show_page(g, id);
        else if (id >= kFirstSignButton && id < kFirstSignButton + kShownSigns) {
            s.entry = s.first * kSignsOfRow + id - kFirstSignButton;
            show_sign_entry(w);
        }
    } else if (id == kScrollBar && note == gui::Note::Slider) s.first = int32_t(value);
    else if (id == kScrollBar && note == gui::Note::SliderChanged) show_signs(w, int32_t(value));
}

// ---- people: where they go, and what they like --------------------------------------------------------------------------------------------
namespace {
enum class Films { One, ManAndWoman, Weapons };             // which there are
constexpr struct { const char* film; Films films; } kPersonInfo[] = {
    {"kid_", Films::ManAndWoman}, {"teen_", Films::ManAndWoman}, {"studie_", Films::ManAndWoman}, {"proll_", Films::ManAndWoman},
    {"buero_", Films::ManAndWoman}, {"bonze_", Films::ManAndWoman},
    {"gruftie_", Films::ManAndWoman}, {"tourie_", Films::ManAndWoman}, {"prommi_", Films::ManAndWoman}, {"fatman_m", Films::One}, {"laufbursche_m", Films::One},
    {"service_", Films::ManAndWoman},
    {"koch_", Films::ManAndWoman}, {"manager_", Films::ManAndWoman}, {"arbeitslos", Films::One}, {"wache_", Films::Weapons}, {"punk_m", Films::One},
    {"kurrier_m", Films::One},
    {"schlaeger_m", Films::One}, {"profikiller_", Films::Weapons}, {"polizist_", Films::Weapons}, {"beamter_m", Films::One}, {"buergermeister_m", Films::One},
    {"werbejunge_m", Films::One},
    {"lieferant_m", Films::One}, {"reinigung_m", Films::One}, {"kammerjaeger_m", Films::One}, {"ratte", Films::One}, {"wurm", Films::One},
    {"kakerlake", Films::One}
    };
constexpr int32_t kPersonNames = 1288, kPersonTexts = 1318; // phrases
constexpr int32_t kTableRows = 8;                           // kinds of buildings that somebody goes to

// Fills in the kinds of buildings to which people of this group go, and how many percent of them do in each zone. Returns the number of kinds.
int32_t count_destinations(Game& g, int32_t group, BuildingType (&types)[kTableRows], int32_t (&percent)[kTableRows][kZones]) {
    constexpr int32_t kTypes = int32_t(Ruin) + 1;
    int32_t people = 0, visits[kTypes][kZones] = {};
    for (int32_t i = 0; i < g.people().live; ++i) {
        Person& p = *g.people().at<Person>(i);
        if (int32_t(p.role()) != group) continue;
        ++people;
        for (int32_t zone = 0; zone < kZones; ++zone) {
            const BuildingType type = p.plan(zone)->type();
            ++visits[int32_t(type == Dock ? Factory : type)][zone];
        }
    }
    int32_t rows = 0;
    for (int32_t type = 0; type < kTypes; ++type) {
        if (std::all_of(std::begin(visits[type]), std::end(visits[type]), [](int32_t n) { return n == 0; })) continue;
        types[rows] = BuildingType(type);
        for (int32_t zone = 0; zone < kZones; ++zone) percent[rows][zone] = percent_of(visits[type][zone], people);
        ++rows;
    }
    return rows;
}
// Left: how much the group likes a style of furniture, and what it expects of a restaurant. Right: ingredients, prices and the like.
void find_tastes(City& town, int32_t group, int32_t (&percent)[9][2]) {
    using ByGroup = int32_t[kGuestGroups];
    constexpr ByGroup kExpectations[] = {{20, 40, 70, 10, 70, 70, 100, 50}, {30, 50, 70, 55, 100, 90, 65, 60}, {10, 20, 30, 50, 40, 70, 80, 60},
        {40, 50, 60, 30, 90, 100, 70, 80}, {30, 10, 0, 20, 80, 100, 60, 40}};
    constexpr ByGroup kHabits[] = {{60, 80, 50, 100, 40, 20, 40, 50}, {40, 70, 90, 50, 100, 30, 60, 80}, {30, 70, 60, 40, 90, 100, 50, 80}};
    constexpr int32_t kLiking[] = {0, 25, 50, 75, 100};     // for a taste of -1 to 1 together with a trend of -1 to 1
    CityFile& file = town.file();
    const Style styles[] = {Style::Simple, Style::Rustic, Style::Modern, Style::Noble};
    for (int32_t i = 0; i < 4; ++i) percent[i][0] = file.style_taste(styles[i])[group];
    for (int32_t i = 0; i < 5; ++i) percent[4 + i][0] = kExpectations[i][group];
    for (int32_t i = 0; i < 6; ++i) percent[i][1] = kLiking[2 + file.trend[i] + file.kind_taste[i][group]];
    for (int32_t i = 0; i < 3; ++i) percent[6 + i][1] = kHabits[i][group];
}
constexpr int32_t kPersonFilm = 2177;
void play_person_film(gui::Window& w, int32_t entry, int32_t variant) {
    constexpr const char* kSexes[] = {"m", "w"}, *kWeapons[] = {"mg", "pistole", "sniper"};
    const auto& info = kPersonInfo[entry];
    char film[64];
    std::snprintf(film, sizeof film, "%s%s", info.film, info.films == Films::One ? "" : info.films == Films::ManAndWoman ? kSexes[variant] : kWeapons[variant]);
    play_film(w, kPersonFilm, film);
}
void show_person_entry(gui::Window& w) {
    enum { kFirstTasteTitle = 2484, kTasteTitlesEnd = 2502, kFirstDestination = 2159, kFirstTaste = 8029 };
    constexpr int32_t kTypeNames = 592;                     // phrases
    constexpr int32_t kTasteRows = 9, kTasteRatings = kRatings + kTableRows * kZones;
    Game& g = game();
    const TownViewState::Table& table = town_view_state().persons;
    int32_t& variant = town_view_state().person_variant;
    mark_line(w, table.entry - table.first);
    show_phrase(w, kName, kPersonNames + table.entry);
    show_phrase(w, kText, kPersonTexts + table.entry);
    variant = int32_t(random().in_range(0, uint32_t(kPersonInfo[table.entry].films)));
    play_person_film(w, table.entry, variant);
    window_ports().sound().play_glossary_person(table.entry, variant);
    variant = 0;
    const bool is_guest = table.entry < kGuestGroups;
    for (int32_t id = kFirstTasteTitle; id < kTasteTitlesEnd; ++id) w.show(id, is_guest);
    constexpr int32_t kLinesOfRatings = 90;
    for (int32_t id = kRatings; id < kRatings + kLinesOfRatings; ++id) w.remove(id);
    if (!is_guest) {
        for (int32_t row = 0; row < kTableRows; ++row) show_phrase(w, kFirstDestination + row, kBlank);
        return;
    }
    int32_t x, y, visits[kTableRows][kZones] = {}, tastes[kTasteRows][2];
    BuildingType types[kTableRows];
    place_of(w, kFirstRating, x, y);
    const int32_t rows = count_destinations(g, table.entry, types, visits);
    for (int32_t row = 0; row < kTableRows; ++row) {
        show_phrase(w, kFirstDestination + row, row < rows ? kTypeNames + int32_t(types[row]) : kBlank);
        for (int32_t zone = 0; zone < kZones; ++zone) add_rating(w, table, kRatings + row * kZones + zone, x, y, zone, row, kSmallRating, visits[row][zone]);
    }
    place_of(w, kFirstTaste, x, y);
    // The original takes the place on the page for the number of the group, which is wrong when the list was scrolled. If the entry is above
    // the page it even reads beside its tables; here it is the group itself then.
    const int32_t place = table.entry - table.first;
    find_tastes(g.played_city(), place >= 0 ? place : table.entry, tastes);
    for (int32_t row = 0; row < kTasteRows; ++row) for (int32_t i = 0; i < 2; ++i)
        add_rating(w, table, kTasteRatings + row * 2 + i, x, y, i, row, "BEWERTUNG2__%02d.spr", tastes[row][i]);
}
} // namespace
void fill_glossary_persons(gui::Window& w) {
    constexpr int32_t kFirstTaste = 8029;
    TownViewState::Table& t = town_view_state().persons;
    open_table(w, t, kPersons, int32_t(std::size(kPersonInfo)) - kRows);
    hide_range(w, kFirstTaste + 1, kFirstTaste + 1 + kOthers);
    show_lines(w, t, t.first, kPersonNames);
    show_person_entry(w);
    hide_all(w, {kFirstRating, kRatingBeside, kRatingBelow, kFirstTaste, 8047, 8046});
}
void on_glossary_persons_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    on_table_event(w, id, note, value, town_view_state().persons, kPersons, kPersonNames, show_person_entry);
}
} // namespace pc2::sim
