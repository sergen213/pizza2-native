// What the companies have achieved: curves over the quarters, and a table of points.
#include <algorithm>
#include <array>
#include <cstdio>
#include "sim/city.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/game_end.h"
#include "sim/game_queries.h"
#include "sim/game_windows.h"
#include "sim/gui_canvas.h"
#include "sim/host.h"
#include "sim/menu_windows.h"
#include "sim/texts.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
constexpr int kSpace = 16, kYes = 131, kNo = 132;           // phrases
constexpr int32_t kEveryPoint = -1;                         // subject: all of them together
constexpr int32_t kSubjects = 8, kOverall = 1232;           // button of kEveryPoint. The others are different in the two windows
constexpr int32_t kNames = 1214, kTotals = 1216;            // by company, every third element. The one between them is a line

// The order of the buttons, which is also the authors' number of the subject.
const Score::Points& points_of(const Score& s, int32_t subject) {
    const Score::Points* const all[kSubjects] = {&s.building_points, &s.mission_points, &s.staff_points, &s.finance_points, &s.advertising_points,
        &s.recipe_points, &s.crime_points, &s.rating_points};
    return *all[subject];
}
int32_t points(const Score& s, int32_t subject) {
    if (subject == kEveryPoint) return s.sums.total;
    const Score::Points& p = points_of(s, subject);
    return p[0] + p[1] + p[2] + p[3];
}

// Both windows end with two buttons. What they do depends on how the game went.
void set_end_buttons(gui::Window& w, int32_t first, int32_t second) {
    constexpr int kQuit = 1647, kMainMenu = 1648, kNewMission = 1650, kBack = 1652, kStartMission = 1653, kLoad = 1654, kRepeat = 1655;
    const auto set = [&](int first_text, int second_text) {
        w.set_button_text(first, texts()[first_text]);
        w.set_button_text(second, texts()[second_text]);
    };
    switch (menu_ports().game_end()) {
    case GameEnd::Quit:
    case GameEnd::GivenUp: set(kQuit, kMainMenu); break;
    case GameEnd::MissionWon: set(kBack, kStartMission); break;
    case GameEnd::FreeGameWon:
    case GameEnd::FreeGameLost: set(kNewMission, kMainMenu); break;
    case GameEnd::MissionLost: set(kLoad, kRepeat); break;
    default: break;
    }
}
void leave_for(Game& g, MenuPage next) {
    g.goes_on() = 0;
    menu_ports().next_page() = next;
}
void press_first_end_button(Game& g) {
    switch (menu_ports().game_end()) {
    case GameEnd::Quit:
    case GameEnd::GivenUp:
        g.goes_on() = 0;
        gui::ports().end_program();
        break;
    case GameEnd::MissionWon: change_view(g, result_view::kCampaigns, 0); break;
    case GameEnd::FreeGameWon:
    case GameEnd::FreeGameLost:
        enter_record(g);
        leave_for(g, MenuPage::FreeGame);
        break;
    case GameEnd::MissionLost: change_view(g, result_view::kLoadGame, 0); break;
    default: break;
    }
}
void press_second_end_button(Game& g) {
    switch (const GameEnd end = menu_ports().game_end()) {
    case GameEnd::Quit:
    case GameEnd::FreeGameWon:
    case GameEnd::FreeGameLost:
    case GameEnd::GivenUp:
        if (end == GameEnd::FreeGameWon || end == GameEnd::FreeGameLost) enter_record(g);
        leave_for(g, MenuPage::Main);
        break;
    case GameEnd::MissionWon: leave_for(g, MenuPage::Play); break;
    case GameEnd::MissionLost: change_view(g, result_view::kCampaigns, 0); break;
    default: break;
    }
}

using Buttons = std::array<int32_t, kSubjects>;
// Presses the button of a subject, and lets up the others.
bool choose_subject(gui::Window& w, const Buttons& buttons, int32_t id) {
    const auto* const chosen = std::ranges::find(buttons, id);
    if (chosen == buttons.end() && id != kOverall) return false;
    for (const int32_t b : buttons) w.press(b, false);
    if (id == kOverall) w.press_text_button(id, true);
    else {
        w.press_text_button(kOverall, false);
        w.press(id, true);
    }
    menu_ports().result_subject() = id == kOverall ? kEveryPoint : int32_t(chosen - buttons.begin());
    return true;
}
void press_subject(gui::Window& w, const Buttons& buttons) {
    const int32_t subject = menu_ports().result_subject();
    if (subject == kEveryPoint) w.press_text_button(kOverall, true);
    else w.press(buttons[size_t(subject)], true);
}
void press_for_good(gui::Window& w, int32_t text_button) {  // the one of this window
    w.press_text_button(text_button, true);
    w.set_feels_mouse(text_button, 0);
}
void set_logo(gui::Window& w, int32_t id, Company& c) {
    char file[32];
    std::snprintf(file, sizeof file, "LOGOS__0%d.spr", c.logo() + 1);
    w.set_picture(id, file);
}
void set_company_colour(gui::Window& w, int32_t company, uint32_t colour) {
    for (int32_t i = 0; i < 3; ++i) w.set_text_colour(kNames + company * 3 + i, colour);
}
void forget(Ptr<Score> (&totals)[kCompanies]) {
    for (Ptr<Score>& s : totals) if (s) {
        host().release(s.get());
        s = nullptr;
    }
}
} // namespace

// ---- curves ------------------------------------------------------------------------------------------------------------------------------------
namespace curves {
enum { kToPoints = 1434, kCanvas = 1409, kHighest, kNow, kFirst = 1431, kSecond, kThisWindow, kShown = 1208 /* by company */, kLogos = 1423 };
constexpr Buttons kButtons = {1196, 1435, 1198, 1195, 1200, 1201, 1199, 1194};

int32_t highest_points(Game& g) {
    int32_t highest = 0;
    for (int32_t c = 0; c < kCompanies; ++c) if (Company* const company = g.company_or_none(c); company && menu_ports().curve_is_shown(c))
        for (int32_t i = 0; i < g.quarter(); ++i) highest = std::max(highest, points(*company->scores().at<Score>(i), menu_ports().result_subject()));
    return highest;
}
void draw(gui::Window& w) {
    Game& g = game();
    const int32_t quarters = g.quarter();
    if (quarters < 1) return;
    auto& canvas = *gui::pointer<gui::Canvas>(w.tell(kCanvas, gui::Kind::Canvas, gui::Message::GetContent));
    canvas.clear();
    gui::Brush* const brush = canvas.round_brush(kZero, 2);            // the authors did not use it in the end
    const Size size = canvas.size();
    const int32_t width = size.width - 2, height = size.height - 2;     // every line has a shadow
    const auto step = float(double(width) / quarters);
    const int32_t highest = highest_points(g);
    print(w, kHighest, "%0.0f", double(highest));
    const float scale = highest > 0 ? float(double(height) / double(float(highest))) : 0;
    for (int32_t c = 0; c < kCompanies; ++c) {
        Company* const company = g.company_or_none(c);
        if (!company || !menu_ports().curve_is_shown(c)) continue;
        float x = 0;
        int32_t y = height;
        for (int32_t i = 0; i < quarters; ++i) {
            const float next_x = float(double(x) + double(step));
            const int32_t next_y = height - int32_t(double(points(*company->scores().at<Score>(i), menu_ports().result_subject())) * double(scale));
            canvas.line(int32_t(x) + 1, y + 2, int32_t(next_x) + 1, next_y + 2, kZero);
            canvas.line(int32_t(x) + 1, y + 1, int32_t(next_x) + 1, next_y + 1, company->colour());
            x = next_x;
            y = next_y;
        }
    }
    canvas.redraw();
    gui::Canvas::delete_brush(brush);
}
void show_subject(gui::Window& w) {
    press_subject(w, kButtons);
    draw(w);
}
} // namespace curves

void fill_result_curves(gui::Window& w) {
    using namespace curves;
    Game& g = game();
    auto& totals = menu_ports().state().curve_totals;
    count_best_scores(g, totals);
    for (int32_t c = 0; c < kCompanies; ++c) {
        const int32_t name = kNames + c * 3, total = kTotals + c * 3;
        Company* const company = g.company_or_none(c);
        if (!company) {
            w.set_text(name, texts()[kSpace]);
            w.set_text(total, texts()[kSpace]);
            for (const int32_t id : {kLogos + c, name + 1, kShown + c}) w.hide_now(id);
            totals[c] = nullptr;
            continue;
        }
        w.set_text(name, company->name());
        print(w, total, "%d", totals[c]->sums.total);
        set_logo(w, kLogos + c, *company);
        w.press(kShown + c, menu_ports().curve_is_shown(c));
        set_company_colour(w, c, company->colour());
    }
    set_help_texts(w, {{kToPoints, 1568}, {1196, 1569}, {1435, 1569}, {1198, 1569}, {1195, 1569}, {1200, 1569}, {1201, 1569}, {1199, 1569}, {1194, 1569},
                       {1208, 1570}, {1209, 1570}, {1210, 1570}, {1211, 1570}, {1212, 1570}, {1213, 1570}});
    w.set_text(kHelpLine, texts()[kSpace]);
    press_for_good(w, kThisWindow);
    set_end_buttons(w, kFirst, kSecond);
    show_subject(w);
    print(w, kNow, "%d/%d", g.clock().shown_quarter, g.clock().year);
}
void on_result_curves_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    using namespace curves;
    show_help_line(w, note, value);
    if (note == gui::Note::WindowHide) forget(menu_ports().state().curve_totals);
    if (note != gui::Note::Button) return;
    if (choose_subject(w, kButtons, id)) show_subject(w);
    else if (id >= kShown && id < kShown + kCompanies) {
        menu_ports().curve_is_shown(id - kShown) = value == 1;
        show_subject(w);
    } else if (id == kFirst) press_first_end_button(game());
    else if (id == kSecond) press_second_end_button(game());
    else if (id == kToPoints) change_view(game(), result_view::kPoints, 0);
}

// ---- points ------------------------------------------------------------------------------------------------------------------------------------
namespace {
// The table has a block for each of four topics and each company: three lines with a name and a value.
struct Line {
    int phrase = kSpace;
    enum Kind { Nothing, Number, Money, Answer } kind = Nothing;
    int32_t value = 0;
};
constexpr int kTopics = 4, kLines = 3;
struct Table {
    int title;                                              // phrases
    int topics[kTopics];
    std::array<Line, kLines> lines[kTopics];
};
Line number(int phrase, int32_t v) { return {phrase, Line::Number, v}; }
Line money(int phrase, int32_t v) { return {phrase, Line::Money, v}; }
Line answer(int phrase, bool v) { return {phrase, Line::Answer, v}; }
constexpr int kTotal = 1614, kBestRestaurant = 1640, kBestGroup = 1642;
Line earned(int32_t v) { return number(1646, v); }

Table overview(const Score& s) {
    return {1574, {1615, 1616, 1617, 1618},
            {{number(1619, s.sums.buildings), number(1611, s.sums.staff), number(1580, s.sums.recipes)},
             {number(1620, s.sums.finances), number(1634, s.sums.advertising), number(1605, s.sums.ratings)},
             {number(1621, s.sums.missions), number(1581, s.sums.crimes), Line{}},
             {number(1622, s.sums.total), Line{}, Line{}}}};
}
Table buildings(const Score& s) {
    const Score::Buildings& b = s.buildings;
    const Score::Points& p = s.building_points;
    constexpr int kLeased = 1623, kBuilt = 1624;
    return {1575, {1583, 1584, 1585, 1586},
            {{number(kLeased, b.restaurants_leased), number(kBuilt, b.restaurants_built), earned(p[0])},
             {number(kLeased, b.warehouses_leased), number(kBuilt, b.warehouses_built), earned(p[1])},
             {number(kBuilt, b.police_stations), money(1635, b.police_donations), earned(p[2])},
             {number(1625, b.headquarters_level), number(1636, b.headquarters_level_since), earned(p[3])}}};
}
Table missions(const Score& s) {
    const Score::Missions& m = s.missions;
    const Score::Points& p = s.mission_points;
    return {1576, {1587, 1588, 1589, 1590},
            {{number(1627, m.rating_improvements), number(1637, m.medals), earned(p[0])},
             {answer(1628, m.is_mayor > 0), money(1635, m.donations_to_mayor), earned(p[1])},
             {number(1629, m.achieved), number(1638, m.failed), earned(p[2])},
             {answer(1630, m.first_goal), answer(1639, m.first_goal), earned(p[3])}}};    // the original shows the first goal twice
}
Table staff(const Score& s) {
    const auto lines = [&](const Score::Count& c, int32_t p) { return std::array{number(kTotal, c.total), number(kBestRestaurant, c.best), earned(p)}; };
    const Score::Points& p = s.staff_points;
    return {1577, {1591, 1592, 1593, 1594}, {lines(s.staff.cooks, p[0]), lines(s.staff.service, p[1]), lines(s.staff.errand_boys, p[2]),
        lines(s.staff.managers, p[3])}};
}
Table finances(const Score& s) {
    const auto lines = [&](const Score::Count& c, int32_t p) { return std::array{number(kTotal, c.total), number(kBestRestaurant, c.best), earned(p)}; };
    const Score::Points& p = s.finance_points;
    return {1578, {1595, 1596, 1597, 1598}, {lines(s.finances.sales, p[0]), lines(s.finances.profit, p[1]), lines(s.finances.yield, p[2]),
        {number(1626, s.finances.cash), Line{}, earned(p[3])}}};
}
Table advertising(const Score& s) {
    const auto lines = [&](const Score::Count& c, int32_t p) { return std::array{number(kTotal, c.total), number(kBestRestaurant, c.best), earned(p)}; };
    const Score::Points& p = s.advertising_points;
    const Score::Advertising& a = s.advertising;
    return {1579, {1599, 1600, 1601, 1602}, {lines(a.expenses, p[0]), lines(a.influence, p[1]), lines(a.guests, p[2]), lines(a.lured_guests, p[3])}};
}
Table recipes(const Score& s) {
    const Score::Recipes& r = s.recipes;
    const Score::Points& p = s.recipe_points;
    return {1580, {1603, 1604, 1605, 1606},
            {{number(kTotal, r.total), number(1613, r.on_menu), earned(p[0])},
             {number(kTotal, r.sold.total), number(1641, r.sold.best), earned(p[1])},
             {number(kTotal, r.rating), number(kBestGroup, r.best_rating), earned(p[2])},
             {number(1631, r.contests_won), number(1643, r.contests_started), earned(p[3])}}};
}
Table crimes(const Score& s) {
    const Score::Crimes& c = s.crimes;
    const Score::Points& p = s.crime_points;
    constexpr int kOwn = 1632, kOpponents = 1644;
    return {1581, {1607, 1608, 1609, 1610},
            {{number(kOwn, c.annoyances), answer(kOpponents, c.most_annoyances == 1), earned(p[0])},
             {number(kOwn, c.attacks), answer(kOpponents, c.most_attacks == 1), earned(p[1])},
             {number(kOwn, c.shots), answer(kOpponents, c.fewest_shots == 1), earned(p[2])},
             {number(1633, c.bombs_set), number(1645, c.bombs_suffered), earned(p[3])}}};
}
Table ratings(const Score& s) {                             // the original shows the points of the first topic everywhere
    const auto lines = [&](const Score::Count& c) { return std::array{number(kTotal, c.total), number(kBestGroup, c.best), earned(s.rating_points[0])}; };
    return {1582, {1611, 1612, 1613, kTotal}, {lines(s.ratings.staff), lines(s.ratings.furniture), lines(s.ratings.menu), lines(s.ratings.overall)}};
}
} // namespace

namespace point_table {
enum { kToCurves = 1445, kFirst = 1443, kSecond, kThisWindow = 1446, kStripes = 1437 /* one for each company */, kCompanyLogos = 1417, kOtherLogos = 1448,
    kTitles = 1233, kCells = 1238 };
constexpr int32_t kCellsOfCompany = 2 * kLines, kCellsOfTopic = kCellsOfCompany * kCompanies;
constexpr Buttons kButtons = {1196, 1447, 1198, 1195, 1200, 1201, 1199, 1194};
int32_t first_cell(int32_t topic, int32_t company) { return kCells + topic * kCellsOfTopic + company * kCellsOfCompany; }

void show_value(gui::Window& w, int32_t value, const Line& l) {
    switch (l.kind) {
    case Line::Nothing: w.set_text(value, texts()[kSpace]); break;
    case Line::Number: print(w, value, "%d", l.value); break;
    case Line::Money: print(w, value, "%d $", l.value); break;
    case Line::Answer: w.set_text(value, texts()[l.value ? kYes : kNo]); break;
    }
}
void show_subject(gui::Window& w) {
    constexpr Table (*kTables[])(const Score&) = {buildings, missions, staff, finances, advertising, recipes, crimes, ratings};
    const int32_t subject = menu_ports().result_subject();
    const auto make = subject == kEveryPoint ? overview : kTables[subject];
    bool has_titles = false;
    for (int32_t c = 0; c < kCompanies; ++c) {
        if (!game().company_or_none(c)) continue;
        const Table t = make(*menu_ports().state().point_totals[c]);
        if (!has_titles) {                                  // there is always a company
            w.set_text(kTitles, texts()[t.title]);
            for (int32_t i = 0; i < kTopics; ++i) w.set_text(kTitles + 1 + i, texts()[t.topics[i]]);
            has_titles = true;
        }
        for (int32_t l = 0; l < kLines; ++l) {
            const auto name = [&](int32_t topic) { w.set_text(first_cell(topic, c) + l, texts()[t.lines[topic][size_t(l)].phrase]); };
            const auto value = [&](int32_t topic) { show_value(w, first_cell(topic, c) + kCellsOfCompany - 1 - l, t.lines[topic][size_t(l)]); };
            // The order of the original, which decides where the texts lie in memory.
            for (int32_t topic = 0; topic < kTopics; ++topic) {
                name(topic);
                if (subject == kEveryPoint) value(topic);
            }
            if (subject != kEveryPoint) for (int32_t topic = 0; topic < kTopics; ++topic) value(topic);
        }
    }
}
} // namespace point_table

void show_company_logo(gui::Window& w, int32_t id, int32_t logo, int32_t colour) {
    char file[64];
    std::snprintf(file, sizeof file, "PLAYLOG_%d_0%d_01.spr", logo + 1, colour + 1);
    w.set_picture(id, file);
}
void fill_result_points(gui::Window& w) {
    using namespace point_table;
    Game& g = game();
    auto& totals = menu_ports().state().point_totals;
    count_best_scores(g, totals);
    for (int32_t c = 0; c < kCompanies; ++c) {
        const int32_t name = kNames + c * 3, total = kTotals + c * 3;
        Company* const company = g.company_or_none(c);
        if (!company) {
            w.hide_now(kOtherLogos + c);
            w.hide_now(kStripes + c);
            for (int32_t topic = 0; topic < kTopics; ++topic) for (int32_t i = 0; i < kCellsOfCompany; ++i) w.hide_now(first_cell(topic, c) + i);
            totals[c] = nullptr;
            w.hide_now(name + 1);
            w.set_text(name, texts()[kSpace]);
            w.set_text(total, texts()[kSpace]);
            w.hide_now(kCompanyLogos + c);
            continue;
        }
        w.set_text(name, company->name());
        print(w, total, "%d", totals[c]->sums.total);
        show_company_logo(w, kOtherLogos + c, company->logo(), company->colour_index());
        set_logo(w, kCompanyLogos + c, *company);
        set_company_colour(w, c, company->colour());
    }
    set_help_texts(w, {{kToCurves, 1555}, {1196, 1556}, {1447, 1557}, {1198, 1558}, {1195, 1559}, {1200, 1560}, {1201, 1561}, {1199, 1562}, {1194, 1563},
        {kOverall, 1564}});
    w.set_text(kHelpLine, texts()[kSpace]);
    press_for_good(w, kThisWindow);
    set_end_buttons(w, kFirst, kSecond);
    press_subject(w, kButtons);
    show_subject(w);
}
void on_result_points_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    using namespace point_table;
    show_help_line(w, note, value);
    if (note == gui::Note::WindowHide) forget(menu_ports().state().point_totals);
    if (note != gui::Note::Button) return;
    if (choose_subject(w, kButtons, id)) show_subject(w);
    else if (id == kFirst) press_first_end_button(game());
    else if (id == kSecond) press_second_end_button(game());
    else if (id == kToCurves) change_view(game(), result_view::kCurves, 0);
}
} // namespace pc2::sim
