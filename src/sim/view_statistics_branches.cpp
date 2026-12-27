// The statistics about restaurants: ratings, guests and earnings of the present quarter by group, and the course of the game as a graph.
#include <algorithm>
#include <cstdio>
#include "sim/ad_campaign.h"
#include "sim/restaurant.h"
#include "sim/stream.h"
#include "sim/text_numbers.h"
#include "sim/view_pages_town.h"
#include "sim/view_town_internal.h"

namespace pc2::sim {
namespace {
enum { kCompanyButton = 1001, kScrollBar = 1010, kAllName = 1016, kTotal = 1019, kDayTitle = 1036, kEnter = 1202, kFirstGraphButton = 1203, kGraphLimit = 2112,
       kGraphEnd, kFirstIncome = 2117, kChosenName = 2145, kGraphTitle, kCanvas = 2155, kGraphsTitle = 2186, kFirstLost = 2200, kFirstEarned = 2210,
       kHelp = 8000 };
enum { kSignOfOne = 1213, kCold, kWarm, kCleanliness, kCondition, kMotivation, kStock };
constexpr int32_t kRows = 5;
constexpr struct { int32_t button, name, profit; } kBranches[kRows] = {{1002, 1017, 1018}, {1003, 1020, 1021}, {1004, 1022, 1023}, {1005, 1024, 1025},
    {1209, 1210, 1211}};
constexpr int32_t kGroups = 9, kColumns = kGroups + 1;      // with celebrities; the last column is for all
constexpr int32_t kRatings = 5, kFaces = 17;
constexpr int32_t kMoods[kColumns] = {1236, 1338, 1423, 1508, 1593, 1678, 1763, 1848, 1933, 2018}; // the last face of the first rating
constexpr int32_t kGuestTexts[kColumns] = {2114, 2118, 2121, 2124, 2127, 2130, 2133, 2136, 2139, 2142}; // the next id: guests that were lost
constexpr int32_t kGuestBars[kGroups] = {2190, 2191, 2193, 2192, 2194, 2195, 2196, 2197, 2198};
constexpr int32_t kLines = 9;
constexpr int32_t kLineNames[kLines] = {2097, 2099, 2101, 2100, 2105, 2104, 2103, 2102, 2106},
    kLineColours[kLines] = {2222, 2223, 2224, 2225, 2227, 2226, 2228, 2229, 2230};
constexpr Colour kColours[kLines] = {0xf80008, 0xf8b800, 0x20f800, 0x18a8a0, 0xaef8, 0xf8, 0xd800f8, 0x289010, 0x556886};
constexpr int32_t kGraphButtons[] = {1203, 1204, 1205, 2220, 2221, 1208}; // order of Course
constexpr int32_t kEverywhere = kAll;

enum class Course : int32_t { GuestsOfDay, SalesOfDay, CapacityOfDay, Guests, Sales, FixedCosts }; // over the eight parts of a day, or over the quarters

auto& state() { return town_view_state().branches; }
Course course() { return Course(state().graph); }
double figure(Company& c, int32_t line, int32_t time, Restaurant* only) {
    switch (course()) {
    case Course::GuestsOfDay: return c.guests(line, time, only);
    case Course::SalesOfDay: return c.sales(line, time, only);
    case Course::CapacityOfDay: return c.use_of_capacity(line, time, only);
    case Course::Guests: return c.guests_in_quarter(line, time, only);
    case Course::Sales: return c.sales_in_quarter(line, time, only);
    case Course::FixedCosts: break;
    }
    return c.fixed_costs(line, time, only);
}
double highest_figure(Company& c, Restaurant* only) {
    switch (course()) {
    case Course::GuestsOfDay: return c.most_guests(only);
    case Course::SalesOfDay: return c.most_sales(only);
    case Course::CapacityOfDay: return c.most_use_of_capacity(only);
    case Course::Guests: return c.most_guests_in_a_quarter(only);
    case Course::Sales: return c.most_sales_in_a_quarter(only);
    case Course::FixedCosts: break;
    }
    return c.most_fixed_costs(only);
}
Restaurant* shown_branch(Company& own) { return state().restaurant == kEverywhere ? nullptr : own.restaurants().at<Restaurant>(state().restaurant); }

void show_branches(Company& own, gui::Window& w, int32_t first) {
    const int32_t count = own.restaurants().live;
    if (count <= kRows) first = 0;
    w.press(kCompanyButton, state().restaurant == kEverywhere);
    show_phrase(w, kAllName, text_id::kTotal);
    show_amount(w, kTotal, state().total);
    w.show(kEnter, state().restaurant != kEverywhere);
    for (int32_t row = 0; row < std::min(count, kRows); ++row) {
        const auto& at = kBranches[row];
        w.press(at.button, first + row == state().restaurant);
        w.set_text(at.name, own.restaurants().at<Restaurant>(first + row)->name());
        show_amount(w, at.profit, state().profits[first + row]);
    }
}
void show_profits(Game& g, gui::Window& w, int32_t first) {
    Company& own = own_company(g);
    const int32_t year = g.clock().year, quarter = g.clock().days, count = own.restaurants().live, all = kAll;
    std::fill_n(state().profits, std::size(state().profits), 0.0f);
    state().total = float(own.profit(year, quarter));
    for (int32_t i = 0; i < count; ++i) {
        Restaurant& r = *own.restaurants().at<Restaurant>(i);
        const float earned = float(r.income(all, year, quarter));
        const double spent = r.expenses(all, year, quarter);
        state().total = float(double(state().total) + (double(earned) - spent));
        state().profits[i] = float(double(earned) - float(spent));
    }
    if (count <= kRows) first = 0;
    const auto show = [&](int32_t id, float profit) {
        w.set_text_colour(id, warning_if(profit < 0));
        show_amount(w, id, profit);
    };
    show(kTotal, state().total);
    for (int32_t row = 0; row < std::min(count, kRows); ++row) show(kBranches[row].profit, state().profits[first + row]);
}

void show_state(Company& own, gui::Window& w) {
    constexpr int32_t kPleasant = 20;                       // degrees
    struct { int32_t temperature, cleanliness, condition, stock, motivation; } sum{};
    const auto add = [&](Restaurant& r) {
        sum.temperature += r.temperature();
        sum.cleanliness += r.cleanliness();
        sum.condition += r.condition();
        sum.stock += r.stock_level();
        sum.motivation += r.mean_motivation();
    };
    const int32_t count = own.restaurants().live;
    if (!count) {
        show_phrase(w, kChosenName, text_id::kNoRestaurants);
        w.hide_now(kSignOfOne);
        for (const int32_t id : {kCold, kWarm, kCleanliness, kCondition, kStock, kMotivation}) w.set_value(id, 0);
        return;
    }
    if (Restaurant* const only = shown_branch(own)) {
        w.set_text(kChosenName, only->name());
        add(*only);
    } else {
        w.show(kSignOfOne, true);
        show_phrase(w, kChosenName, text_id::kAllRestaurants);
        for (int32_t i = 0; i < count; ++i) add(*own.restaurants().at<Restaurant>(i));
        for (int32_t* const value : {&sum.temperature, &sum.cleanliness, &sum.condition, &sum.stock, &sum.motivation}) *value /= count;
    }
    const bool cold = sum.temperature < kPleasant;          // two sliders, the left one for less than pleasant
    constexpr int32_t kFreezing = 10, kPercentPerDegree = 10;
    w.set_value(kCold, cold ? (sum.temperature - kFreezing) * kPercentPerDegree : 0);
    w.set_value(kWarm, cold ? 0 : (sum.temperature - kPleasant) * kPercentPerDegree);
    w.set_value(kCleanliness, sum.cleanliness);
    w.set_value(kCondition, sum.condition);
    w.set_value(kStock, sum.stock);
    w.set_value(kMotivation, sum.motivation);
}

struct Figures {                                            // of one group of guests, or of all
    int32_t ratings[kRatings] = {};                         // staff, furniture, menu, advertising, restaurant
    int32_t guests = 0, lost = 0;
    float income = 0;
};
void show_figures(gui::Window& w, const Figures& f, int32_t column, bool with_ratings) {
    constexpr int32_t kTitles[kRatings] = {1668, 1666, 1669, 1672, 1667}; // phrases
    if (with_ratings) for (int32_t i = 0; i < kRatings; ++i) show_mood(w, kMoods[column] + i * kFaces, -1, f.ratings[i], texts()[kTitles[i]]);
    show_number(w, kGuestTexts[column], f.guests);
    show_number(w, kGuestTexts[column] + 1, f.lost);
    w.set_text(kFirstIncome + column * 3, Hundredths(f.income).text);
}
void show_bars(gui::Window& w, const int32_t (&guests)[kGroups], const int32_t (&lost)[kGroups], const int32_t (&earned)[kGroups]) {
    constexpr int32_t kBottom = 15, kSmall = 36, kLarge = 94; // pixels
    constexpr int32_t kQuarter = 25, kRed = 0x0000ff, kYellow = 0x00ffff, kGreen = 0x00a000;
    const auto draw = [&w](int32_t id, int32_t value, int32_t most, int32_t length) {
        gui::Canvas& c = canvas(w, id);
        c.clear();
        if (most) {
            const int32_t percent = value * 100 / most;
            c.fill(0, 0, percent * length / 100, kBottom, percent <= kQuarter ? kRed : percent <= 3 * kQuarter ? kYellow : kGreen);
        }
        c.redraw();
    };
    const auto most = [](const int32_t (&values)[kGroups]) { return std::max(0, *std::max_element(values, values + kGroups)); };
    const int32_t most_guests = most(guests), most_lost = most(lost), most_earned = most(earned);
    for (int32_t i = 0; i < kGroups; ++i) {
        draw(kGuestBars[i], guests[i], most_guests, kSmall);
        draw(kFirstLost + i, lost[i], most_lost, kSmall);
        draw(kFirstEarned + i, earned[i], most_earned, kLarge);
    }
}
void show_groups(Game& g, gui::Window& w, bool with_ratings) {
    Company& own = own_company(g);
    const int32_t count = own.restaurants().live;
    if (!count) {
        for (int32_t column = 0; column < kColumns; ++column) {
            for (int32_t i = 0; i < kRatings; ++i) w.show(kMoods[column] - (kFaces - 1) + i * kFaces, true); // the first face
            for (const int32_t id : {kGuestTexts[column], kGuestTexts[column] + 1, kFirstIncome + column * 3}) show_phrase(w, id, kBlank);
        }
        return;
    }
    Restaurant* const only = shown_branch(own);
    Figures all;
    int32_t guests[kGroups], lost[kGroups], earned[kGroups];
    for (int32_t group = 0; group < kGroups; ++group) {
        Figures f;
        int32_t campaigns = 0;
        const auto add = [&](Restaurant& r, int32_t number) {
            f.ratings[0] += r.staff_rating(group);
            f.ratings[1] += r.room_rating(group);
            f.ratings[2] += r.menu_rating(group);
            if (AdCampaign* const c = own.advertising_of(number); c && c->running()) {
                f.ratings[3] += bar_length(c->rating_for(g.own_player_company(), group));
                ++campaigns;
            }
            f.ratings[4] += r.rating(group, true);
            f.guests += r.guests_of_today(group, -1);
            f.lost += r.lost_guests(group);
            f.income = float(r.income(group, g.clock().year, g.clock().days) + f.income);
        };
        if (only) add(*only, only->number());
        else {
            for (int32_t i = 0; i < count; ++i) add(*own.restaurants().at<Restaurant>(i), i);
            for (int32_t i = 0; i < kRatings; ++i) if (i != 3) f.ratings[i] /= count;
            if (campaigns) f.ratings[3] /= campaigns;
        }
        guests[group] = f.guests;
        lost[group] = f.lost;
        earned[group] = truncate(f.income);
        show_figures(w, f, group, with_ratings);
        for (int32_t i = 0; i < kRatings; ++i) all.ratings[i] += f.ratings[i];
        all.guests += f.guests;
        all.lost += f.lost;
        all.income = float(double(f.income) + all.income);
    }
    for (int32_t& r : all.ratings) r /= kGroups;
    show_figures(w, all, kColumns - 1, with_ratings);
    show_bars(w, guests, lost, earned);
}

void draw_graph(Game& g, gui::Window& w) {
    constexpr int32_t kPartsOfDay = 8, kEdge = 3;
    Company& own = own_company(g);
    gui::Canvas& c = canvas(w, kCanvas);
    c.clear();
    Restaurant* const only = shown_branch(own);
    const int32_t played = g.clock().days;
    if (!played) {
        for (const int32_t id : {kGraphLimit, kGraphEnd}) show_phrase(w, id, kBlank);
        return show_no_data(c, *state().font);
    }
    const bool of_day = course() < Course::Guests;
    const Quarters quarters(played);
    const int32_t first = of_day ? 0 : quarters.first, end = of_day ? kPartsOfDay : quarters.end;
    const int32_t lines = course() == Course::CapacityOfDay ? 4 : course() == Course::FixedCosts ? 7 : kLines;
    const int32_t most = truncate(highest_figure(own, only));
    const int32_t width = c.size().width - kEdge, height = c.size().height - kEdge;
    const float step = float(double(width) / (of_day ? kPartsOfDay : quarters.count()));
    w.set_text(kGraphLimit, most > 0 ? Hundredths(most).text : texts()[kBlank]);
    print(w, kGraphEnd, "%d/%d", g.clock().shown_quarter + 1, g.clock().year);
    const float scale = most > 0 ? float(double(height) / float(most)) : 0;
    gui::Brush* const unused = c.round_brush(0, 3);         // the original makes it for lines that it draws in another way now
    for (int32_t line = 0; line < lines; ++line) {
        const double begin = of_day ? figure(own, line, kPartsOfDay, only) : 0;
        draw_curve(c, height, step, 1, float(begin > 0 ? height - begin * scale : height), first, end, kColours[line],
                   [&](int32_t i) { return figure(own, line, i, only) * scale; });
    }
    c.redraw();
    gui::Canvas::delete_brush(unused);
}
void show_graph(Game& g, gui::Window& w) {
    constexpr int32_t kGroupNames = 475, kCapacityNames = 573, kCostNames = 577; // phrases
    constexpr int32_t kCapacities = 4, kCosts = 7;
    int32_t names = kGroupNames, count = kLines, title = text_id::kGuestsOverTime;
    switch (course()) {
    case Course::GuestsOfDay: case Course::Guests: break;
    case Course::SalesOfDay: case Course::Sales: title = text_id::kSalesOverTime; break;
    case Course::CapacityOfDay: names = kCapacityNames, count = kCapacities, title = text_id::kCapacityOverTime; break;
    case Course::FixedCosts: names = kCostNames, count = kCosts, title = text_id::kFixedCostsOverTime; break;
    }
    for (const int32_t id : kLineColours) w.hide_now(id);
    for (int32_t i = 0; i < count; ++i) {
        show_phrase(w, kLineNames[i], names + i);
        w.show(kLineColours[i], true);
    }
    for (int32_t i = count; i < kLines; ++i) show_phrase(w, kLineNames[i], kBlank);
    show_phrase(w, kGraphTitle, title);
    draw_graph(g, w);
}
void show_figures_again(Game& g, gui::Window& w) {
    show_profits(g, w, state().shown);
    show_state(own_company(g), w);
    show_groups(g, w, true);
}
void choose_branch(Game& g, gui::Window& w, int32_t row) {
    w.press(kCompanyButton, false);
    for (const auto& b : kBranches) w.press(b.button, false);
    w.show(kEnter, true);
    w.press(kBranches[row].button, true);
    const int32_t position = state().first + row;
    if (state().restaurant == position) return;
    state().restaurant = position;
    tell_main_window(g, kOtherRestaurant, uint32_t(own_company(g).restaurants().at<Restaurant>(position)->number()));
    show_figures_again(g, w);
    show_graph(g, w);
}
} // namespace

void fill_branches(gui::Window& w, bool opens) {
    Game& g = game();
    auto& s = state();
    town_view_ports().at_end(w, TownViewPorts::Page::Branches);
    w.set_range(kCold, 0, 100, true);
    load_graph_font(s.font);
    Company& own = own_company(g);
    const List& all = own.restaurants();
    const int32_t count = all.live;
    s.total = 0;
    std::fill_n(s.profits, std::size(s.profits), 0.0f);
    if (!count) s.restaurant = kEverywhere;
    else if (s.restaurant >= 0) s.restaurant = g.shown_restaurant() ? all.position_of(address_of(g.shown_restaurant().get())) : kEverywhere;
    for (const auto& b : kBranches) show_all(w, {b.button, b.name, b.profit}, count != 0);
    w.show(kScrollBar, count != 0);
    w.show(kEnter, s.restaurant != kEverywhere);
    if (count > kRows) {
        s.first = std::min(std::max(s.restaurant, 0), count - kRows);
        s.shown = s.first;
        set_scroll_bar(w, kScrollBar, count - kRows, s.first);
    } else if (count) {
        w.hide_now(kScrollBar);
        for (int32_t row = kRows - 1; row >= count; --row) hide_all(w, {kBranches[row].button, kBranches[row].name, kBranches[row].profit});
    }
    if (opens) {                                            // of the faces of every rating one is seen
        for (const int32_t last : kMoods) for (int32_t rating = 0; rating < kRatings; ++rating) {
            int32_t faces[kFaces];
            for (int32_t i = 0; i < kFaces; ++i) faces[i] = last - (kFaces - 1) + rating * kFaces + i;
            w.add_group(gui::Group::Kind::OneVisible, faces);
        }
        w.add_group(gui::Group::Kind::OneDown, kGraphButtons);
    }
    w.press(kGraphButtons[s.graph], true);
    show_phrase(w, kDayTitle, text_id::kLastQuarter);
    show_phrase(w, kGraphsTitle, text_id::kSinceOpening);
    show_profits(g, w, s.shown);
    show_branches(own, w, s.first);
    show_graph(g, w);
    show_state(own, w);
    show_groups(g, w, true);
}
void end_branches() { release(state().font); }
void on_branch_statistics_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    Game& g = game();
    auto& s = state();
    if ((note == gui::Note::Button || note == gui::Note::Slider || note == gui::Note::SliderChanged) && g.dialog()) close_dialog(g);
    // A restaurant was given up since the page was filled. It then shows what there is, as it would when it is opened; the original crashes.
    const int32_t count = own_company(g).restaurants().live, row_of_button = int32_t(std::ranges::find(kBranches, id, [](const auto& b) {
        return b.button;
    }) - std::begin(kBranches));
    const int32_t first = id == kScrollBar ? int32_t(value) / kSliderStep : s.first;
    const bool is_row = note == gui::Note::Button && row_of_button < kRows, scrolls = id == kScrollBar
        && (note == gui::Note::Slider || note == gui::Note::SliderChanged);
    if ((is_row && first + row_of_button >= count) || (scrolls && first + std::min(count, kRows) > count)) return fill_branches(w, false);
    switch (note) {
    case gui::Note::Button:
        if (id == kHelp) return help(g, "sk_filiale.txt", text_id::kBranchStatistics);
        if (id == kCompanyButton) {
            w.press(kCompanyButton, true);
            w.hide_now(kEnter);
            for (const auto& b : kBranches) w.press(b.button, false);
            if (s.restaurant == kEverywhere) return;
            s.restaurant = kEverywhere;
            show_figures_again(g, w);
            return show_graph(g, w);
        }
        if (id == kEnter) {
            if (Restaurant* const r = own_company(g).restaurants().at<Restaurant>(s.restaurant)) tell_main_window(g, kEnterRestaurant, address_of(r));
            return;
        }
        for (int32_t row = 0; row < kRows; ++row) if (id == kBranches[row].button) return choose_branch(g, w, row);
        for (int32_t i = 0; i < int32_t(std::size(kGraphButtons)); ++i) if (id == kGraphButtons[i]) {
            s.graph = i;
            return show_graph(g, w);
        }
        break;
    case gui::Note::Slider: if (id == kScrollBar) s.first = s.shown = int32_t(value) / kSliderStep; break;
    case gui::Note::SliderChanged:
        if (id != kScrollBar) break;
        s.shown = int32_t(value) / kSliderStep;
        show_branches(own_company(g), w, s.shown);
        break;
    case gui::Note::Answer:
        if (id == kOtherRestaurant) {
            if (int32_t(value) == kEverywhere) break;
            if (Restaurant* const r = own_company(g).restaurants().at<Restaurant>(int32_t(value))) {
                s.restaurant = r->number();
                fill_branches(w, false);
            }
        } else if (id == kDayHasPassed || id == kHourHasPassed) {
            show_figures_again(g, w);
            if (id == kDayHasPassed) show_graph(g, w);
        }
        break;
    default: break;
    }
}
void save_branches(Writer& out) { for (const int32_t* const n : {&state().restaurant, &state().graph, &state().first}) out.put(*n); }
void load_branches(Reader& in) { for (int32_t* const n : {&state().restaurant, &state().graph, &state().first}) in.get(*n); }
} // namespace pc2::sim
