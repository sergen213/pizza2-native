// The screen of the statistics, and the balance of the company and its restaurants.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include "sim/game_queries.h"
#include "sim/new_list.h"
#include "sim/restaurant.h"
#include "sim/stream.h"
#include "sim/menu_windows.h"
#include "sim/text_numbers.h"
#include "sim/view_pages_town.h"
#include "sim/view_town_internal.h"

namespace pc2::sim {
namespace {
constexpr int32_t kHelp = 8000;
} // namespace

// ---- the screen ------------------------------------------------------------------------------------------------------------------------
namespace {
enum { kBefore = 1013, kAfter, kNameArea = 1036, kName = 1039, kMoney = 8002, kLogo = 8006 };
void show_chosen(Game& g, gui::Window& w, bool tells_page) {
    auto& state = town_view_state().statistics;
    Restaurant& r = *state.company->restaurants().at<Restaurant>(state.restaurant);
    show_restaurant(g, r);
    state.restaurant = r.number();
    w.set_text(kName, r.name());
    if (tells_page) g.page()->notify(kOtherRestaurant, gui::Note::Answer, uint32_t(r.number()));
}
} // namespace
void open_statistics_screen(gui::Window& w) {
    constexpr int32_t kLeftKey = 305, kRightKey = 307, kCompaniesPage = 5; // that page is not about restaurants
    Game& g = game();
    auto& state = town_view_state().statistics;
    int32_t& group = town_view_state().statistics_views;
    ignore_decorations(w);
    town_view_ports().at_end(w, TownViewPorts::Page::StatisticsScreen);
    w.add_hotkey(kBefore, kLeftKey);
    w.add_hotkey(kAfter, kRightKey);
    show_tutorial_if_running(g);
    state.company = &own_company(g);
    if (group != -1) w.remove_group(group);
    group = group_view_buttons(g, w, kStatisticsButton);
    show_time(g, &w);
    show_logo(w, kLogo, &own_company(g));
    if (Restaurant* const r = g.shown_restaurant().get()) {
        state.restaurant = r->number();
        w.set_text(kName, r->name());
    } else if (state.company->restaurants().live < 1) {
        show_phrase(w, kName, text_id::kNoRestaurants);
        state.restaurant = -1;
    } else {
        state.restaurant = 0;
        w.set_text(kName, state.company->restaurants().at<Restaurant>(0)->name());
    }
    const bool about_restaurants = g.page_number(g.view()) != kCompaniesPage;
    if (about_restaurants) show_all(w, {kBefore, kAfter});
    else {
        show_phrase(w, kName, text_id::kAllTogether);
        hide_all(w, {kBefore, kAfter});
    }
    w.set_feels_mouse(kNameArea, about_restaurants);
    show_money(g, w, kMoney);
    hide_range(w, 8007, 8102);
}
void end_statistics_screen() {
    game().money_display()->close();
    town_view_state().statistics_views = -1;
}
void on_statistics_screen_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    Game& g = game();
    auto& state = town_view_state().statistics;
    if (on_screen_event(g, w, id, note, value, kStatisticsButton)) return;
    if (note == gui::Note::Button) {
        if (state.company->restaurants().live <= 0) return;
        if (id == kBefore || id == kAfter) {
            state.restaurant = id == kBefore ? restaurant_before(g, state.restaurant, true) : restaurant_after(g, state.restaurant, true);
            show_chosen(g, w, true);
        } else if (id == kNameArea) choose_town(g, kRestaurantWasChosen, texts()[text_id::kChooseRestaurant], texts()[kBlank],
            list_of_restaurants(*state.company), 0, &w);
    } else if (note == gui::Note::Answer) switch (id) {
    case kOtherStatistics:
        close_page(g);
        window_ports().menu().show(int32_t(open_statistics_page(g)));
        break;
    case kRestaurantWasChosen: case kOtherRestaurant:
        if (Restaurant* const r = state.company->restaurants().at<Restaurant>(id == kRestaurantWasChosen ? g.dialog_value() : int32_t(value))) {
            state.restaurant = r->number();
            show_chosen(g, w, id == kRestaurantWasChosen);
        }
        break;
    case kEnterRestaurant:
        show_restaurant(g, *from_address<Restaurant>(value));
        change_view(g, Game::RestaurantView, 0);
        break;
    case kStatisticsPageChanges: open_statistics_screen(w); break;
    case kTabsChanged: mark_statistics_tabs(*g.tabs()); break;
    default: break;
    }
}

// ---- the balance: costs on the left, income on the right, for a quarter or a year ----------------------------------------------------------
namespace balance {
enum { kCompany = 1001, kScrollBar = 1010, kCompanyName = 1016, kCompanyProfit = 1019, kProfitTitle = 1088, kProfit, kLossTitle = 1194, kLoss,
       kSumOfIncome = 1199, kSumOfCosts = 1201, kEnter = 1202, kPeriodNext, kPeriod, kPeriodBefore, kQuarterBefore, kQuarter, kQuarterNext, kFrames = 1215 };
constexpr int32_t kRows = 8;
constexpr struct { int32_t button, name, profit; } kBranches[kRows] = {{1002, 1017, 1018}, {1003, 1020, 1021}, {1004, 1022, 1023}, {1005, 1024, 1025},
    {1009, 1026, 1027}, {1008, 1028, 1029}, {1007, 1030, 1031}, {1006, 1032, 1033}};
constexpr int32_t kCosts[kExpenses] = {1042, 1045, 1046, 1049, 1050, 1053, 1062, 1065, 1066, 1069, 1070, 1073, 1054, 1057, 1061, 1075, 1076, 1079, 1058, 1080,
    1083, 1084, 1087, 8003, 8005};
constexpr int32_t kIncome[kIncomes] = {1138, 1141, 1142, 1145, 1146, 1149, 1150, 1153, 1154, 1157, 1158, 1161, 1162, 1165, 1166, 1169, 1170, 1173, 1174, 1177,
    1210, 1214, 1186, 1197, 1189, 1190};
constexpr int32_t kNames[kSales + 1] = {1139, 1140, 1143, 1144, 1147, 1148, 1151, 1152, 1155, 1156, 1159, 1160, 1163, 1164, 1167, 1168, 1171, 1172, 1175, 1176,
    1209};
constexpr int32_t kRestaurantCosts = 20;                    // the other kinds, and the headquarters, only the company has
constexpr int32_t kFormer = 20, kRestaurantGroups = 9;      // income: of restaurants that are gone; of a restaurant: groups with celebrities
constexpr int32_t kWholeYear = 0, kChosenFreely = -1, kPeriods = 6, kFirstPeriodName = 279;

static auto& state() { return town_view_state().balance; }
static int32_t first_year() { return town_view_state().first_year; }
// since the beginning
static int32_t quarter_number() { return state().quarter == kWholeYear ? kAll : state().quarter - 1 + (state().year - first_year()) * 4; }
static bool is_present(Game& g) { return state().year == g.clock().year && (state().quarter == g.clock().shown_quarter + 1 || state().quarter == kWholeYear); }

static void show_branches(Game& g, gui::Window& w, int32_t first) {
    const List& all = own_company(g).restaurants();
    const int32_t count = all.live, last = state().quarter == kWholeYear ? (state().year - first_year()) * 4 + 4 : quarter_number();
    if (count <= kRows) first = 0;
    const auto existed = [&](int32_t position) { return all.at<Restaurant>(position)->opened_on() <= last; };
    // Also when it is gone, where the original crashes.
    if (state().restaurant >= 0 && (!all.at<Restaurant>(state().restaurant) || !existed(state().restaurant))) state().restaurant = kAll;
    w.press(kCompany, state().restaurant == kAll);
    show_phrase(w, kCompanyName, text_id::kTotal);
    show_amount(w, kCompanyProfit, state().total);
    w.show(kEnter, state().restaurant != kAll);
    for (int32_t row = 0; row < std::min(count, kRows); ++row) {
        const int32_t position = first + row;
        const auto& at = kBranches[row];
        w.press(at.button, position == state().restaurant);
        w.set_text(at.name, all.at<Restaurant>(position)->name());
        show_amount(w, at.profit, state().profits[position]);
        if (existed(position)) w.show(at.button, true);
        else {
            w.hide_now(at.button);
            show_phrase(w, at.profit, kBlank);
        }
    }
}
static void show_profits(Game& g, gui::Window& w, int32_t first) {
    const int32_t count = own_company(g).restaurants().live;
    if (count <= kRows) first = 0;
    w.set_text_colour(kCompanyProfit, warning_if(state().total < 0));
    show_amount(w, kCompanyProfit, state().total);
    for (int32_t row = 0; row < std::min(count, kRows); ++row) {
        const float profit = state().profits[first + row];
        w.set_text_colour(kBranches[row].profit, warning_if(profit < 0));
        if (w.is_visible(kBranches[row].button)) show_amount(w, kBranches[row].profit, profit);
    }
}
static void add(float& sum, double x) { sum = float(x + sum); }
// Books are closed at the end of a day. Until then the ones of the restaurants have to be added to those of the company.
static void compute_profits(Game& g) {
    Company& own = own_company(g);
    const int32_t year = state().year, quarter = quarter_number(), today = g.clock().days;
    state().total = float(own.profit(year, quarter));
    for (int32_t i = 0; i < own.restaurants().live; ++i) {
        Restaurant& r = *own.restaurants().at<Restaurant>(i);
        const float earned = float(r.income(kAll, year, quarter)), spent = float(r.expenses(kAll, year, quarter));
        if (is_present(g)) add(state().total, float(r.income(kAll, year, today)) - r.expenses(kAll, year, today));
        state().profits[i] = float(double(earned) - spent);
    }
}
struct Sums { float income = 0, costs = 0; };
// What only a company has: the labels of its costs and incomes, which are hidden for a single restaurant.
constexpr int32_t kCostLabels[] = {1048, 1082, 1085, 8004, 8002, 1086}, kIncomeLabels[] = {1188, 1191};
constexpr int32_t kRewards = kIncome[int(Income::MissionReward)], kProtection = kIncome[int(Income::ProtectionMoney)],
    kHouse = kCosts[int(Expense::Headquarters)];

static void show_company(Game& g, gui::Window& w, Sums& sums) {
    Company& own = own_company(g);
    const List& all = own.restaurants();
    const int32_t year = state().year, quarter = quarter_number(), today = g.clock().days, count = all.live;
    const bool present = is_present(g);
    for (int32_t kind = 0; kind < kExpenses; ++kind) {
        float cost = float(own.expenses(kind, year, quarter));
        if (present) for (int32_t i = 0; i < count; ++i) add(cost, all.at<Restaurant>(i)->expenses(kind, year, today));
        add(sums.costs, cost);
        show_amount(w, kCosts[kind], cost);
    }
    for (int32_t kind = kRestaurantCosts; kind < kExpenses; ++kind) w.show(kCosts[kind], true);
    w.show(kHouse, true);
    for (const int32_t id : kCostLabels) w.show(id, true);
    float income[kIncomes] = {};
    if (!present) {
        constexpr int32_t kAccountOfYear = -2;
        const int32_t account = quarter == kAll ? kAccountOfYear : quarter;
        for (int32_t i = 0; i < kSales; ++i) {
            const char* const name = own.account_name(i, year, account);
            w.set_text(kNames[i], name);
            const double earned = own.income(i, year, account);
            add(sums.income, earned);
            if (std::strlen(name) != 1) show_amount(w, kIncome[i], earned);
            else w.set_text(kIncome[i], name);              // there was no such restaurant
        }
        for (int32_t kind = kFormer; kind < kIncomes; ++kind) {
            const double earned = own.income(kind, year, account);
            income[kind] = float(earned);
            add(sums.income, earned);
        }
    } else {
        float shown = 0, booked = 0;                        // the difference comes from restaurants that are gone
        for (int32_t i = 0; i < count; ++i) {
            Restaurant& r = *all.at<Restaurant>(i);
            const float earned = float(r.income(kAll, year, quarter)), sales = float(r.sales(year, quarter));
            add(shown, earned);
            add(sums.income, earned);
            add(booked, r.income(kAll, year, today));
            show_amount(w, kIncome[i], sales);
            w.set_text(kNames[i], r.name());
        }
        for (int32_t i = count; i < kSales; ++i) hide_all(w, {kIncome[i], kNames[i]});
        for (int32_t i = 0; i < kSales; ++i) add(booked, own.income(i, year, quarter));
        for (int32_t kind = kFormer; kind < kIncomes; ++kind) {
            float earned = float(own.income(kind, year, quarter));
            for (int32_t i = 0; i < count; ++i) add(earned, all.at<Restaurant>(i)->income(kind, year, today));
            income[kind] = earned;
            add(sums.income, earned);
            show_amount(w, kIncome[kind], earned);
        }
        if (const double missing = double(booked) - shown; missing > 0) add(income[kFormer], missing);
    }
    show_amount(w, kIncome[kFormer], income[kFormer]);
    show_all(w, {kProtection, kRewards});
    for (const int32_t id : kIncomeLabels) w.show(id, true);
    for (int32_t kind = kFormer + 1; kind < kIncomes; ++kind) show_amount(w, kIncome[kind], income[kind]);
}
static void show_one(gui::Window& w, Restaurant& r, Sums& sums) {
    constexpr int32_t kGroupName = 475;
    const int32_t year = state().year, quarter = quarter_number();
    for (int32_t kind = 0; kind < kRestaurantCosts; ++kind) {
        const double cost = r.expenses(kind, year, quarter);
        add(sums.costs, cost);
        show_amount(w, kCosts[kind], cost);
    }
    w.hide_now(kHouse);
    for (int32_t kind = kRestaurantCosts; kind < kExpenses; ++kind) w.hide_now(kCosts[kind]);
    for (const int32_t id : kCostLabels) w.hide_now(id);
    for (int32_t group = 0; group < kRestaurantGroups; ++group) {
        const double earned = r.income(group, year, quarter);
        add(sums.income, earned);
        show_amount(w, kIncome[group], earned);
        show_phrase(w, kNames[group], kGroupName + group);
    }
    for (int32_t i = kRestaurantGroups; i <= kFormer; ++i) hide_all(w, {kIncome[i], kNames[i]});
    for (int32_t kind = kFormer + 1; kind < kIncomes; ++kind) {
        const double earned = r.income(kind, year, quarter);
        add(sums.income, earned);
        show_amount(w, kIncome[kind], earned);
    }
    for (const int32_t id : kIncomeLabels) w.hide_now(id);
    hide_all(w, {kProtection, kRewards});
}
static void show_books(Game& g, gui::Window& w) {
    compute_profits(g);
    Restaurant* only = nullptr;
    if (state().restaurant >= 0 && !(only = own_company(g).restaurants().at<Restaurant>(state().restaurant))) return;
    for (int32_t i = 0; i <= kSales; ++i) show_all(w, {kIncome[i], kNames[i]});
    Sums sums;
    if (state().restaurant == kAll) show_company(g, w, sums);
    else show_one(w, *only, sums);
    const double profit = double(sums.income) - sums.costs;
    const bool lost = profit < 0;
    if (lost) {
        for (const int32_t id : {kLoss, kLossTitle}) w.set_text_colour(id, kBad);
        show_amount(w, kLoss, -profit);
        show_phrase(w, kLossTitle, text_id::kLoss);
        for (const int32_t id : {kProfitTitle, kProfit}) show_phrase(w, id, kBlank);
    } else {
        show_amount(w, kProfit, profit);
        show_phrase(w, kProfitTitle, text_id::kProfit);
        for (const int32_t id : {kProfit, kProfitTitle}) w.set_text_colour(id, kGood);
        for (const int32_t id : {kLoss, kLossTitle}) show_phrase(w, id, kBlank);
    }
    for (const int32_t id : {kSumOfCosts, kSumOfIncome}) show_amount(w, id, std::max(sums.income, sums.costs));
    show_profits(g, w, state().shown);
}

static void show_period(gui::Window& w) {
    w.set_button_text(kPeriod, texts()[state().period == kChosenFreely ? text_id::kChosenPeriod : kFirstPeriodName + state().period]);
    char text[64];
    if (state().quarter == kWholeYear) std::snprintf(text, sizeof text, "%04d", state().year);
    else std::snprintf(text, sizeof text, "%d.%s %02d", state().quarter, texts()[text_id::kQuarter], state().year % 100);
    w.set_button_text(kQuarter, text);
}
static void show_everything(Game& g, gui::Window& w) {
    show_period(w);
    show_branches(g, w, state().shown);
    show_books(g, w);
}
static int32_t last_quarter_of_year(Game& g) { return state().year == g.clock().year ? g.clock().shown_quarter + 1 : 4; }
// Through quarters and whole years.
static void turn_quarters(Game& g, gui::Window& w, int32_t step) {
    int32_t &year = state().year, &quarter = state().quarter;
    quarter += step;
    if (quarter < 0) {
        --year;
        quarter = 4;
        if (year < first_year()) {
            year = first_year();
            quarter = kWholeYear;
        }
    } else if (const int32_t most = last_quarter_of_year(g); quarter > most) {
        if (year == g.clock().year) quarter = most;
        else {
            ++year;
            quarter = kWholeYear;
        }
    }
    state().period = kChosenFreely;
    show_everything(g, w);
}
static void go_back(Game& g, gui::Window& w, int32_t quarters) {
    int32_t &year = state().year, &quarter = state().quarter;
    for (quarter -= quarters; quarter < 1;) {
        quarter += 4;
        if (--year < first_year()) {
            quarter = 1;
            year = first_year();
        }
    }
    show_everything(g, w);
}
// 0 to 3: that many quarters ago; 4: this year; 5: the last one. step leads to the next one that has been played already.
static void choose_period(Game& g, gui::Window& w, int32_t step) {
    enum { kThisYear = 4, kLastYear };
    const Clock& now = g.clock();
    int32_t& period = state().period;
    const auto exists = [&](int32_t p) { return p < kThisYear ? p <= now.days : p == kThisYear || now.year != first_year(); };
    if (step) do {
        period += step;
        if (period >= kPeriods) {
            period = 0;
            break;
        }
        if (period < 0) period = kPeriods - 1;
    } while (!exists(period));
    if (period < 0 || period >= kPeriods) return;
    state().year = now.year;
    if (period < kThisYear) {
        state().quarter = now.shown_quarter + 1;
        return go_back(g, w, period);
    }
    state().year = std::max(state().year - (period == kLastYear), first_year());
    state().quarter = kWholeYear;
    show_everything(g, w);
}
static void choose_branch(Game& g, gui::Window& w, int32_t row) {
    w.press(kCompany, false);
    for (const auto& b : kBranches) w.press(b.button, false);
    w.show(kEnter, true);
    w.press(kBranches[row].button, true);
    const int32_t position = state().first + row;
    if (state().restaurant == position) return;
    state().restaurant = position;
    if (Restaurant* const r = own_company(g).restaurants().at<Restaurant>(position)) {
        tell_main_window(g, kOtherRestaurant, uint32_t(r->number()));
        show_books(g, w);
    }
}
static void list_periods(Game& g) {
    List* const lines = new_list();
    for (int32_t i = 0; i < kPeriods; ++i) lines->add(new_entry(texts()[kFirstPeriodName + i], uint32_t(i)));
    choose_from_list(g, kPeriodChosen, texts()[text_id::kBalance], texts()[text_id::kChoosePeriod], lines, state().period, nullptr);
}
static void list_quarters(Game& g) {                        // value: year * 8 + quarter
    List* const lines = new_list();
    int32_t marked = 0;
    for (int32_t year = g.clock().year, quarter = g.clock().shown_quarter + 1; year >= first_year();) {
        char text[32];
        if (quarter == kWholeYear) std::snprintf(text, sizeof text, "%04d", year);
        else std::snprintf(text, sizeof text, "%d.%s %04d", quarter, texts()[text_id::kQuarter], year);
        lines->add(new_entry(text, uint32_t(year * 8 | quarter)));
        if (year == state().year && quarter == state().quarter) marked = lines->live - 1;
        if (--quarter < 0) {
            quarter = 4;
            --year;
        }
    }
    choose_from_list(g, kQuarterChosen, texts()[text_id::kBalance], texts()[text_id::kChoosePeriod], lines, marked, nullptr);
}
} // namespace balance
void fill_balance(gui::Window& w) {
    using namespace balance;
    constexpr int32_t kNeverShown = -9999;
    Game& g = game();
    auto& s = state();
    if (s.year == kNeverShown) s.year = first_year();
    if (s.year < first_year()) {
        s.year = first_year();
        s.quarter = kWholeYear;
    }
    town_view_ports().at_end(w, TownViewPorts::Page::Balance);
    const List& all = own_company(g).restaurants();
    const int32_t count = all.live;
    s.total = 0;
    std::fill_n(s.profits, std::size(s.profits), 0.0f);
    if (!count) s.restaurant = kAll;
    else if (s.restaurant >= 0) s.restaurant = g.shown_restaurant() ? all.position_of(address_of(g.shown_restaurant().get())) : kAll;
    w.show(kScrollBar, count != 0);
    w.show(kEnter, s.restaurant != kAll);
    for (const auto& b : kBranches) show_all(w, {b.button, b.name, b.profit}, count != 0);
    if (count > kRows) {
        s.first = std::min(std::max(s.restaurant, 0), count - kRows);
        s.shown = s.first;
        set_scroll_bar(w, kScrollBar, count - kRows, s.first);
    } else if (count) {
        w.hide_now(kScrollBar);
        for (int32_t row = kRows - 1; row >= count; --row) hide_all(w, {kBranches[row].button, kBranches[row].name, kBranches[row].profit, kFrames + row});
    }
    if (s.period != kChosenFreely) choose_period(g, w, 0);
    show_branches(g, w, s.first);
    show_books(g, w);
    show_period(w);
}
void on_balance_statistics_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    using namespace balance;
    Game& g = game();
    auto& s = state();
    if ((note == gui::Note::Button || note == gui::Note::Slider || note == gui::Note::SliderChanged) && g.dialog()) close_dialog(g);
    switch (note) {
    case gui::Note::Button: switch (id) {
        case kHelp: help(g, "sk_bilanz.txt", text_id::kBalance); break;
        case kCompany:
            w.press(kCompany, true);
            w.hide_now(kEnter);
            for (const auto& b : kBranches) w.press(b.button, false);
            if (s.restaurant == kAll) break;
            s.restaurant = kAll;
            show_books(g, w);
            break;
        case kEnter:
            if (Restaurant* const r = own_company(g).restaurants().at<Restaurant>(s.restaurant)) tell_main_window(g, kEnterRestaurant, address_of(r));
            break;
        case kPeriodBefore: choose_period(g, w, -1); break;
        case kPeriodNext: choose_period(g, w, 1); break;
        case kPeriod: list_periods(g); break;
        case kQuarterBefore: turn_quarters(g, w, -1); break;
        case kQuarterNext: turn_quarters(g, w, 1); break;
        case kQuarter: list_quarters(g); break;
        default: for (int32_t row = 0; row < kRows; ++row) if (id == kBranches[row].button) choose_branch(g, w, row);
        }
        break;
    case gui::Note::Slider: if (id == kScrollBar) s.first = s.shown = int32_t(value) / kSliderStep; break;
    case gui::Note::SliderChanged:
        if (id != kScrollBar) break;
        s.shown = int32_t(value) / kSliderStep;
        show_branches(g, w, s.shown);
        break;
    case gui::Note::Answer: switch (id) {
        case kRestaurantIsGone: case kDayHasPassed:
            if (s.period != kChosenFreely) choose_period(g, w, 0);
            [[fallthrough]];
        case kHourHasPassed: show_books(g, w); break;
        case kOtherRestaurant:
            if (int32_t(value) == kAll) break;
            if (Restaurant* const r = own_company(g).restaurants().at<Restaurant>(int32_t(value))) {
                s.restaurant = r->number();
                fill_balance(w);
            }
            break;
        case kQuarterChosen:
            s.quarter = g.dialog_value() & 7;
            s.year = g.dialog_value() >> 3;
            turn_quarters(g, w, 0);
            break;
        case kPeriodChosen:
            s.period = g.dialog_value();
            choose_period(g, w, 0);
            break;
        case kMoneyHasChanged: if (is_present(g)) show_books(g, w); break;
        default: break;
        }
        break;
    default: break;
    }
}
void save_balance(Writer& out) {
    for (const int32_t* const n : {&balance::state().year, &balance::state().quarter, &balance::state().first, &balance::state().restaurant}) out.put(*n);
}
void load_balance(Reader& in) {
    for (int32_t* const n : {&balance::state().year, &balance::state().quarter, &balance::state().first, &balance::state().restaurant}) in.get(*n);
}
} // namespace pc2::sim
