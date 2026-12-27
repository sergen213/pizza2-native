// The page of the main menu for a free game: rivals, city, goals. And the list that opens from it.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <strings.h>
#include "sim/archives.h"
#include "sim/city_file.h"
#include "sim/gui_menu.h"
#include "sim/host.h"
#include "sim/menu_windows.h"
#include "sim/names.h"
#include "sim/new_list.h"
#include "sim/portraits.h"
#include "sim/sound.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
constexpr int32_t kRivals = GameSettings::kCompanies - 1;
constexpr int32_t kLeastMoney = 70, kMostMoney = 990, kMoneyStep = 10, kMostTalent = 6; // money in percent of the usual sum
constexpr int32_t kMostHeadquarters = 6, kForEver = 11;     // years
constexpr int32_t kChosenGoals = 3, kNoGoal = -1, kGoals = 44, kUnusedGoal = 1;    // the unused one is a second goal of a campaign

// The user is company 0, whose row has fewer elements.
constexpr int32_t row(int32_t company) { return 1100 + company * 8; }
enum InRow : int32_t { kIcon = 0, kLine = 1, kLessMoney = 2, kMoreMoney, kMoreTalent, kLessTalent, kTalent, kMoney, kRowEnd };
enum Element : int32_t {
    kDifficulty = 1031, kDifficultyText,
    kFewerStartHeadquarters = 1018, kMoreStartHeadquarters, kMoreMostHeadquarters = 1073, kLessMostHeadquarters,
    kYears = 1076, kYearsText, kPopulation = 1079, kPopulationText,
    kMostHeadquartersText = 1085, kStartHeadquartersText,
    kNames = 1087,                                          // of person and company, for each company
    kRecordNames = 1170, kRecordPoints = 1173,
    kPreviousCity = 1151, kCityName, kNextCity,
    kGoalButtons = 1154,                                    // three for each goal: previous, name, next
    kTakesPart = 1182, kHasMissions = 1187, kHaveRestaurants, kHasStart, kHasMost,
    kMainMenu = 1250, kStart, kCityPicture = 1252, kPortrait, kLogo,
};
constexpr int32_t goal_button(int32_t goal) { return kGoalButtons + goal * 3 + 1; }

FreeGameState& page() { return menu_ports().state().free_game; }
CityFile* city(int32_t number) { return page().cities.at<CityFile>(number); }
const char* city_name(int32_t number) { return city(number) ? city(number)->name : "???"; }
const char* short_name(int32_t number) { return city(number) ? city(number)->short_name : "???"; }
const char* goal_name(int32_t goal) {
    constexpr int kNone = 1158, kFirst = 1023;              // phrases
    return texts()[goal < 0 ? kNone : kFirst + goal];
}
void set_number(gui::Window& w, int32_t id, int32_t v) { print(w, id, "%d", v); }

// ---- parts of the page ----------------------------------------------------------------------------------------------------------------------
void show_portrait(gui::Window& w, const CompanyChoice& c, int32_t id) { program().portraits->show(address_of(&w), id, c.look, c.portrait); }
void show_rival(gui::Window& w, int32_t rival, bool shown) {
    constexpr int32_t kPictures[][kRivals] = {{1236, 1238, 1237, 1241, 1242}, {1255, 1259, 1257, 1261, 1263}, {1256, 1260, 1258, 1262, 1264}};
    const int32_t i = rival - 1;
    for (int32_t name = 0; name < 2; ++name) w.show(kNames + rival * 2 + name, shown);
    for (int32_t id = row(rival); id < row(rival) + kRowEnd; ++id) w.show(id, shown);
    w.show(1216 + i * 4, shown);
    w.show(1218 + i * 4, shown);
    w.show(1244 + i, shown);
    for (const auto& p : kPictures) w.show(p[i], shown);
}
// Without rivals there are neither goals nor missions.
void show_rivals(gui::Window& w) {
    constexpr int32_t kAboutGoals[] = {kHasMissions, 1081, 1163, 1164, 1165};
    bool any = false;
    for (int32_t c = 1; c <= kRivals; ++c) {
        const bool is_there = menu_ports().settings().companies[c].takes_part;
        any |= is_there;
        show_rival(w, c, is_there);
    }
    for (const int32_t id : kAboutGoals) w.show(id, any);
    for (int32_t id = kGoalButtons; id < kGoalButtons + kChosenGoals * 3; ++id) w.show(id, any);
}
void show_advantages(gui::Window& w) {
    const GameSettings& s = menu_ports().settings();
    print(w, row(0) + kMoney, "%d%%", s.companies[0].money);
    for (int32_t c = 1; c <= kRivals; ++c) {
        print(w, row(c) + kMoney, "%d%%", s.companies[c].money);
        const int32_t talent = s.companies[c].more_talent;
        w.set_text_colour(row(c) + kTalent, talent == 0 ? kZero : talent < 0 ? kNegative : kPositive);
        set_number(w, row(c) + kTalent, talent);
    }
}
void show_population(gui::Window& w) { print(w, kPopulationText, "%d %s", menu_ports().settings().population, texts()[text_id::kInhabitants]); }
void show_years(gui::Window& w) {
    constexpr int kYear = 439, kManyYears = 440, kNoEnd = 441;
    const int32_t years = menu_ports().settings().play_time;
    if (years == kForEver) w.set_text(kYearsText, texts()[kNoEnd]);
    else print(w, kYearsText, "%d %s", years, texts()[years < text_id::kDeleteGame ? kYear : kManyYears]);
}
void show_difficulty(gui::Window& w) { w.set_text(kDifficultyText, texts()[text_id::kDifficultyBase + menu_ports().settings().difficulty]); }
void show_city_picture(gui::Window& w) {
    const int32_t number = menu_ports().settings().mission;
    char file[64];
    std::snprintf(file, sizeof file, "maps\\%s.spr", short_name(number));
    w.set_picture(kCityPicture, file);
    window_ports().sound().play_town_building(number);
}

// The best players of the city. Before anybody has played there, they are invented.
void show_records(gui::Window& w) {
    const char* const name = short_name(menu_ports().settings().mission);
    char key[64], file[64];
    std::snprintf(key, sizeof key, "%s.hi", name);
    Records r;
    if (!menu_ports().read_record(key, r)) {
        std::snprintf(file, sizeof file, "names_%s.txt", name);
        NameTable* const own = menu_ports().load_names(file);
        NameTable& names = own ? *own : menu_ports().names();
        r = {};
        constexpr int32_t kMostPoints = 30'000, kFewerPoints = 10'000;
        int32_t points = kMostPoints;
        for (auto& p : r.places) {
            names.full_name(int32_t(random().in_range(0, 1)), p.name, texts()[text_id::kSpace]);
            p.points = points;
            points -= kFewerPoints;
        }
        if (own) window_ports().remove(reinterpret_cast<Object*>(own));
        menu_ports().write_record(key, r);
    }
    for (int32_t i = 0; i < 3; ++i) {
        w.set_text(kRecordNames + i, r.places[i].name);
        set_number(w, kRecordPoints + i, r.places[i].points);
    }
}
void show_city(gui::Window& w) {
    show_city_picture(w);
    show_records(w);
}

// Every city that there is a file for: alone in its directory first, then those in the archives.
void add_city(List& cities, const char* file) {
    CityFile* const c = load_city_file(window_ports().archives(), file);
    if (!c) return;
    for (int32_t i = 0; i < cities.count; ++i) if (!strcasecmp(cities.at<CityFile>(i)->short_name, c->short_name)) return host().release(c);
    cities.add(c);
}
void find_cities(List& cities) {
    constexpr char kDirectory[] = "daten\\";
    constexpr size_t kLength = sizeof kDirectory - 1;
    cities.clear();
    menu_ports().each_loose_city([&](const char* file) { add_city(cities, file); });
    Archives& archives = window_ports().archives();
    Archives::Cursor c{};
    c.index = -1;                                           // before the first one
    while (archives.next(c))
        if (!std::strncmp(c.name, kDirectory, kLength) && std::strstr(c.name, ".ini")) add_city(cities, c.name + kLength);
}

void take_last_settings() {
    const UserOptions& o = menu_ports().options();
    GameSettings& s = menu_ports().settings();
    s.has_missions = o.has_missions == 1;
    s.rivals_have_restaurants = o.rivals_have_restaurants == 1;
    s.has_start_headquarters = o.has_start_headquarters == 1;
    s.has_most_headquarters = o.has_most_headquarters == 1;
    s.start_headquarters = o.start_headquarters;
    s.most_headquarters = o.most_headquarters;
    s.play_time = o.play_time;
    s.difficulty = o.difficulty;
    s.population = o.population;
    std::ranges::copy(o.goals, s.goals);
    s.mission = 0;
    for (int32_t i = 0; i < page().cities.count; ++i) if (!strcasecmp(city(i)->short_name, o.city)) {
        s.mission = i;
        break;
    }
}
void take_last_rivals() {
    const UserOptions& o = menu_ports().options();
    CompanyChoice (&companies)[GameSettings::kCompanies] = menu_ports().settings().companies;
    for (int32_t c = 0; c < GameSettings::kCompanies; ++c) {
        companies[c].money = o.rival_money[c];
        companies[c].more_talent = o.rival_talent[c];
        companies[c].takes_part = o.rival_takes_part[c];
    }
    companies[0].more_talent = 0;                           // what the user has not given to his character
    for (const int32_t t : o.talents) companies[0].more_talent -= t;
    for (int32_t c = 1; c <= kRivals; ++c) {
        if (companies[c].colour == companies[0].colour) companies[c].colour = menu_ports().spare_colour();
        if (companies[c].logo == companies[0].logo) companies[c].logo = menu_ports().spare_logo();
    }
}
void keep_settings() {
    const GameSettings& s = menu_ports().settings();
    UserOptions& o = menu_ports().options();
    o.has_missions = s.has_missions;
    o.rivals_have_restaurants = s.rivals_have_restaurants;
    o.has_start_headquarters = s.has_start_headquarters;
    o.has_most_headquarters = s.has_most_headquarters;
    o.population = s.population;
    o.start_headquarters = s.start_headquarters;
    o.most_headquarters = s.most_headquarters;
    o.play_time = s.play_time;
    o.difficulty = s.difficulty;
    std::ranges::copy(s.goals, o.goals);
    const char* const name = city(s.mission)->short_name;
    std::strcpy(o.city, name);
    std::strcpy(menu_ports().settings().city, name);
    for (int32_t c = 0; c < GameSettings::kCompanies; ++c) {
        o.rival_money[c] = s.companies[c].money;
        o.rival_talent[c] = s.companies[c].more_talent;
        o.rival_takes_part[c] = s.companies[c].takes_part;
    }
}

// ---- the list ----------------------------------------------------------------------------------------------------------------------------------
namespace choices {
constexpr int32_t kRows = 19, kStep = 100;                  // the slider counts in hundredths of a line
enum { kTitle = 1089, kScrollBar = 1122, kButtons = 2000, kLines = 3000 };
}
void show_choices(int32_t first) {
    using namespace choices;
    FreeGameState& p = page();
    const int32_t count = std::min(p.lines->live, kRows);
    if (p.lines->live <= kRows) first = 0;
    for (int32_t i = 0; i < count; ++i) {
        p.list->press(kButtons + i, first + i == p.marked);
        p.list->set_text(kLines + i, p.lines->at<ListEntry>(first + i)->text);
    }
}
void open_choices(int32_t reply, const char* title, List* lines) {
    using namespace choices;
    FreeGameState& p = page();
    uint32_t number;
    gui::Window& w = *window_ports().open(Window::MissionGoals, number);
    p.list = &w;
    p.reply = reply;
    p.lines = lines;
    p.marked = p.first = 0;
    w.set_text(kTitle, title);
    const int32_t count = lines->live;
    if (count > kRows) {
        w.set_range(kScrollBar, 0, (count - kRows) * kStep, true);
        w.set_value(kScrollBar, p.first * kStep);
        w.follow_slider(kScrollBar, true);
    } else {
        w.hide_now(kScrollBar);
        for (int32_t i = kRows - 1; i >= count; --i) {
            w.hide_now(kButtons + i);
            w.hide_now(kLines + i);
        }
    }
    show_choices(p.first);
    window_ports().menu().show(int32_t(number));
    p.list_is_open = 1;
}
void close_choices() {
    FreeGameState& p = page();
    if (List* const lines = p.lines.get()) {
        for (int32_t i = 0, n = lines->live; i < n; ++i) if (auto* const line = lines->at<Object>(i)) window_ports().remove(line);
        window_ports().remove(reinterpret_cast<Object*>(lines));
        p.lines = nullptr;
    }
    gui::Window* const w = p.list.get();
    p.list = nullptr;
    window_ports().menu().close(w);
}
void add_line(List& to, const char* text, int32_t value) {
    auto* const line = static_cast<ListEntry*>(host().allocate(sizeof(ListEntry)));
    line->create(text, uint32_t(value), 0);
    to.add(line);
}
void choose_city() {
    List* const cities = new_list();
    for (int32_t i = 0; i < page().cities.live; ++i) add_line(*cities, city_name(i), i);
    open_choices(kCityChosen, texts()[text_id::kChooseCity], cities);
}
void choose_goal(int32_t which) {
    List* const goals = new_list();
    add_line(*goals, goal_name(kNoGoal), kNoGoal);
    const auto& chosen = menu_ports().settings().goals;
    for (int32_t goal = 0; goal < kGoals; ++goal) {
        bool is_free = goal != kUnusedGoal;
        for (int32_t i = 0; i < kChosenGoals; ++i) if (i != which && chosen[i] == goal) is_free = false;
        if (is_free) add_line(*goals, goal_name(goal), goal);
    }
    char title[128];
    std::snprintf(title, sizeof title, texts()[text_id::kChooseGoal], which + 1);
    open_choices(kFirstGoalChosen + which, title, goals);
}

// ---- buttons --------------------------------------------------------------------------------------------------------------------------------------
bool press_in_row(gui::Window& w, int32_t id) {
    const int32_t c = (id - row(0)) / kRowEnd, button = (id - row(0)) % kRowEnd;
    if (id < row(0) || c >= GameSettings::kCompanies || button < kLessMoney || button > kLessTalent || (c == 0 && button > kMoreMoney)) return false;
    CompanyChoice& company = menu_ports().settings().companies[c];
    switch (button) {
    case kLessMoney: company.money = std::max(company.money - kMoneyStep, kLeastMoney); break;
    case kMoreMoney: company.money = std::min(company.money + kMoneyStep, kMostMoney); break;
    case kMoreTalent: company.more_talent = std::min(company.more_talent + 1, kMostTalent); break;
    default: company.more_talent = std::max(company.more_talent - 1, -kMostTalent); break;
    }
    show_advantages(w);
    return true;
}
bool press_goal(gui::Window& w, int32_t id) {
    const int32_t which = (id - kGoalButtons) / 3, button = (id - kGoalButtons) % 3;
    if (id < kGoalButtons || which >= kChosenGoals) return false;
    if (button == 1) {
        choose_goal(which);
        return true;
    }
    int32_t& goal = menu_ports().settings().goals[which];
    if (button == 0) {
        if (--goal < kNoGoal) goal = kGoals - 1;
        else if (goal == kUnusedGoal) --goal;
    } else {
        if (++goal == kGoals) goal = kNoGoal;
        else if (goal == kUnusedGoal) ++goal;
    }
    w.set_button_text(goal_button(which), goal_name(goal));
    return true;
}
void show_chosen_city(gui::Window& w, int32_t number) {
    menu_ports().settings().mission = number;
    w.set_button_text(kCityName, city_name(number));
    show_city(w);
}
void start_game() {
    menu_ports().next_page() = MenuPage::Play;
    if (page().list_is_open) close_choices();
    keep_settings();
    write_options();
    GameSettings& s = menu_ports().settings();
    if (std::ranges::any_of(s.companies + 1, s.companies + GameSettings::kCompanies, [](const CompanyChoice& c) { return c.takes_part != 0; })) return;
    std::ranges::fill(s.goals, kNoGoal);
    s.has_missions = 0;
}
void press(gui::Window& w, int32_t id, uint32_t value) {
    GameSettings& settings = menu_ports().settings();
    const int32_t cities = page().cities.live;
    switch (id) {
    case kFewerStartHeadquarters:
    case kMoreStartHeadquarters:
        settings.start_headquarters = id == kFewerStartHeadquarters ? std::max(settings.start_headquarters - 1, 0)
            : std::min(settings.start_headquarters + 1, settings.most_headquarters);
        set_number(w, kStartHeadquartersText, settings.start_headquarters);
        break;
    case kMoreMostHeadquarters:
        settings.most_headquarters = std::min(settings.most_headquarters + 1, kMostHeadquarters);
        set_number(w, kMostHeadquartersText, settings.most_headquarters);
        break;
    case kLessMostHeadquarters:
        settings.most_headquarters = std::max(settings.most_headquarters - 1, 0);
        if (settings.most_headquarters < settings.start_headquarters) {
            settings.start_headquarters = settings.most_headquarters;
            set_number(w, kStartHeadquartersText, settings.start_headquarters);
        }
        set_number(w, kMostHeadquartersText, settings.most_headquarters);
        break;
    case kPreviousCity: show_chosen_city(w, settings.mission - 1 < 0 ? cities - 1 : settings.mission - 1); break;
    case kNextCity: show_chosen_city(w, settings.mission + 1 == cities ? 0 : settings.mission + 1); break;
    case kCityName: choose_city(); break;
    case kHasMissions:
        settings.has_missions = value != 0;
        show_rivals(w);
        break;
    case kHaveRestaurants: settings.rivals_have_restaurants = value != 0; break;
    case kHasStart: settings.has_start_headquarters = value != 0; break;
    case kHasMost: settings.has_most_headquarters = value != 0; break;
    case kMainMenu:
        menu_ports().next_page() = MenuPage::Main;
        if (page().list_is_open) close_choices();
        break;
    case kStart: start_game(); break;
    default:
        if (press_goal(w, id) || press_in_row(w, id)) break;
        if (id >= kTakesPart && id < kTakesPart + kRivals) {
            settings.companies[1 + id - kTakesPart].takes_part = int32_t(value);
            show_rivals(w);
        }
        break;
    }
}
// Beside a goal stands what has to be done, otherwise the text of the button itself.
void show_help(gui::Window& w, int32_t id, uint32_t value) {
    constexpr int kFirstHint = 1067, kBeforeHints = 454;
    const auto& goals = menu_ports().settings().goals;
    for (int32_t which = 0; which < kChosenGoals; ++which) {
        if (id != goal_button(which) || goals[0] == kNoGoal) continue;      // the first goal decides, also for the others
        // So a missing second goal shows what the original has before its table: the name of a style.
        w.set_text(kHelpLine, texts()[goals[which] == kNoGoal ? kBeforeHints : kFirstHint + goals[which]]);
        return;
    }
    show_help_line(w, gui::Note::Hover, value);
}
} // namespace

void fill_free_game(gui::Window& w) {
    constexpr int32_t kRivalPortraits[kRivals] = {1255, 1259, 1257, 1261, 1264}, kRivalLogos[kRivals] = {1256, 1260, 1258, 1262, 1263};
    set_help_texts(w, {{row(0) + kLessMoney, 1540}, {row(0) + kMoreMoney, 1540}, {row(1) + kLessMoney, 1540}, {row(1) + kMoreMoney, 1540},
        {row(2) + kLessMoney, 1540}, {row(2) + kMoreMoney, 1540},
                       {row(3) + kLessMoney, 1540}, {row(3) + kMoreMoney, 1540}, {row(4) + kLessMoney, 1540}, {row(4) + kMoreMoney, 1540},
                       {row(5) + kLessMoney, 1540}, {row(5) + kMoreMoney, 1540},
                       {row(0) + kLessTalent, 1541}, {row(0) + kMoreTalent, 1541}, {row(1) + kLessTalent, 1541}, {row(1) + kMoreTalent, 1541},
                       {row(2) + kLessTalent, 1541}, {row(2) + kMoreTalent, 1541},
                       {row(3) + kLessTalent, 1541}, {row(3) + kMoreTalent, 1541}, {row(4) + kLessTalent, 1541}, {row(4) + kMoreTalent, 1541},
                       {row(5) + kLessTalent, 1541}, {row(5) + kMoreTalent, 1541},
                       {kTakesPart, 1542}, {kTakesPart + 1, 1542}, {kTakesPart + 2, 1542}, {kTakesPart + 3, 1542}, {kTakesPart + 4, 1542}, {kHasMissions, 1543},
                       {kHaveRestaurants, 1544},
                       {kFewerStartHeadquarters, 1545}, {kMoreStartHeadquarters, 1545}, {kHasStart, 1545}, {kLessMostHeadquarters, 1546},
                       {kMoreMostHeadquarters, 1546}, {kHasMost, 1546},
                       {kPopulation, 1547}, {kYears, 1548}, {kPreviousCity, 1549}, {kNextCity, 1549}, {kCityName, 1549}, {kCityPicture, 1550},
                       {kGoalButtons, 1551}, {kGoalButtons + 2, 1551}, {kGoalButtons + 1, 1551}, {kGoalButtons + 3, 1551}, {kGoalButtons + 5, 1551},
                       {kGoalButtons + 4, 1551},
                       {kGoalButtons + 6, 1551}, {kGoalButtons + 8, 1551}, {kGoalButtons + 7, 1551}, {kDifficulty, 1552}, {kMainMenu, 1553}, {kStart, 1554}});
    w.set_text(kHelpLine, texts()[text_id::kSpace]);
    page().page = &w;
    for (const InRow i : {kLine, kLessTalent, kMoreTalent, kTalent}) w.hide_now(row(0) + i);
    for (int32_t c = 0; c < GameSettings::kCompanies; ++c) for (const InRow i : {kLessMoney, kMoreMoney}) make_repeating(w, row(c) + i);
    GameSettings& settings = menu_ports().settings();
    const CompanyChoice& user = settings.companies[0];
    w.set_text(kNames, user.player_name);
    w.set_text(kNames + 1, user.company_name);
    show_portrait(w, user, kPortrait);
    show_company_logo(w, kLogo, user.logo, user.colour);
    find_cities(page().cities);
    take_last_settings();
    show_records(w);
    take_last_rivals();
    for (int32_t c = 1; c <= kRivals; ++c) {
        const CompanyChoice& rival = settings.companies[c];
        w.set_text(kNames + c * 2, rival.player_name);
        w.set_text(kNames + c * 2 + 1, rival.company_name);
        show_portrait(w, rival, kRivalPortraits[c - 1]);
        show_company_logo(w, kRivalLogos[c - 1], rival.logo, rival.colour);
    }
    for (int32_t c = 1; c <= kRivals; ++c) w.press(kTakesPart + c - 1, settings.companies[c].takes_part);
    show_rivals(w);
    w.press(kHasMissions, settings.has_missions);
    w.press(kHaveRestaurants, settings.rivals_have_restaurants);
    w.press(kHasStart, settings.has_start_headquarters);
    w.press(kHasMost, settings.has_most_headquarters);
    set_number(w, kStartHeadquartersText, settings.start_headquarters);
    set_number(w, kMostHeadquartersText, settings.most_headquarters);
    const auto set_slider = [&](int32_t id, int32_t first, int32_t last, int32_t value) {
        w.set_range(id, first, last, false);
        w.set_value(id, value);
        w.follow_slider(id, true);
    };
    set_slider(kPopulation, 100, 500, settings.population);
    set_slider(kYears, 10, kForEver * 10, settings.play_time * 10);
    set_slider(kDifficulty, 0, 10, settings.difficulty);
    w.set_button_text(kCityName, city_name(settings.mission));
    for (int32_t i = 0; i < kChosenGoals; ++i) w.set_button_text(goal_button(i), goal_name(settings.goals[i]));
    show_advantages(w);
    show_population(w);
    show_years(w);
    show_difficulty(w);
    show_city_picture(w);
}
void on_free_game_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    GameSettings& s = menu_ports().settings();
    switch (note) {
    case gui::Note::Button: press(w, id, value); break;
    case gui::Note::Hover: show_help(w, id, value); break;
    case gui::Note::HoverLeave: show_help_line(w, note, value); break;
    case gui::Note::SliderChanged:
        if (id == kDifficulty) s.difficulty = int32_t(value);
        else if (id == kYears) s.play_time = int32_t(value) / 10;
        else if (id == kPopulation) s.population = int32_t(value);
        [[fallthrough]];
    case gui::Note::Slider:
        if (id == kDifficulty) show_difficulty(w);
        else if (id == kYears) show_years(w);
        else if (id == kPopulation) show_population(w);
        break;
    case gui::Note::Answer: {
        const int32_t chosen = page().chosen;
        if (id == kCityChosen) show_chosen_city(w, chosen);
        else if (id >= kFirstGoalChosen && id < kFirstGoalChosen + kChosenGoals) {
            const int32_t which = id - kFirstGoalChosen;
            w.set_button_text(goal_button(which), goal_name(chosen));
            s.goals[which] = chosen;
        }
        break;
    }
    default: break;
    }
}
void on_free_game_list_event(gui::Window&, int32_t id, gui::Note note, uint32_t value) {
    using namespace choices;
    FreeGameState& p = page();
    if (note == gui::Note::Button && id >= kButtons && id < kButtons + kRows) {
        const int32_t line = p.first + id - kButtons;
        p.first = line;
        p.chosen = int32_t(p.lines->at<ListEntry>(line)->value);
        p.page->notify(p.reply, gui::Note::Answer, 1);
        close_choices();
        p.first = line;
        p.list_is_open = 0;
    } else if (id == kScrollBar && note == gui::Note::Slider) p.first = int32_t(value) / kStep;
    else if (id == kScrollBar && note == gui::Note::SliderChanged) show_choices(int32_t(value) / kStep);
}
} // namespace pc2::sim
