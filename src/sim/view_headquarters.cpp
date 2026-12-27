// The pages about the user's headquarters: what they are, their next extension, his gangsters and his guards.
#include <algorithm>
#include <cstdio>
#include "sim/building.h"
#include "sim/city.h"
#include "sim/game_queries.h"
#include "sim/person.h"
#include "sim/restaurant.h"
#include "sim/rivals.h"
#include "sim/rounding.h"
#include "sim/text_numbers.h"
#include "sim/view_pages_town.h"
#include "sim/view_town_internal.h"
#include "sim/warehouse.h"

namespace pc2::sim {
namespace {
constexpr int32_t kHelp = 8000;
void set_company_logo(gui::Window& w, int32_t id, Company& c) {
    char file[64];
    std::snprintf(file, sizeof file, "LOGOS__0%d.spr", c.logo() + 1);
    w.set_picture(id, file);
}
void refuse_for_money(Game& g, int32_t title = kAttention) { refuse(g, title, kNoMoney); }
} // namespace

// ---- the next extension --------------------------------------------------------------------------------------------------------
namespace extension {
enum { kExtend = 1101, kCost = 1103, kHours, kPictures = 1084, kLogosEnd = 1096, kBars = 1114 };
constexpr int32_t kLevels = 6, kAdvantages = 5;
constexpr int32_t kTexts[kAdvantages] = {1105, 1110, 1112, 1111, 1113};
constexpr const char *kAdvertise = "newwerbung.spr", *kRival = "newkonkurent.spr", *kGangster = "newgangster.spr", *kPolice = "newpolizei.spr",
    *kAnnoy = "newaergern.spr",
                     *kManager = "newmanager.spr", *kRecipes = "newrezeptauto.spr", *kAttack = "newangreifen.spr";
struct Level { int32_t count, first_phrase; const char* pictures[kAdvantages]; };
constexpr Level kNext[kLevels - 1] = {{5, 988, {kAdvertise, kRival, kGangster, kPolice, kAnnoy}},
                                      {5, 993, {kAdvertise, kManager, kRecipes, kGangster, kAnnoy}},
                                      {4, 998, {kGangster, kAttack, kAttack, kAnnoy}},
                                      {5, 1002, {kAttack, kAttack, kAttack, kAttack, kAnnoy}},
                                      {5, 1007, {kAttack, kAttack, kAttack, kAttack, kAnnoy}}};
static void show_levels(Game& g, gui::Window& w) {          // of all companies
    constexpr int32_t kLogos[kCompanies] = {8001, 8002, 8003, 8005, 8006, 8004};
    for (int32_t i = 0; i < kCompanies; ++i) {
        Company* const c = g.company_or_none(i);
        if (!c) {
            w.hide_now(kLogos[i]);
            continue;
        }
        const int32_t level = c->level();
        w.show(kLogos[i], true);
        set_company_logo(w, kLogos[i], *c);
        if (level <= 0) continue;
        gui::Canvas& bar = canvas(w, kBars + i);
        bar.clear();
        const Size s = bar.size();
        bar.fill(0, s.height - s.height * level / kLevels - 1, s.width, s.height, c->colour());
        bar.redraw();
    }
}
static int32_t cost(Game& g, int32_t level) {
    const int32_t usual = g.city(own_company(g).headquarters()->city())->extension_cost(Work::Headquarters, level);
    Missions& m = missions(g);
    return m.free_headquarters_extension() ? 0 : m.cheap_headquarters_extension() ? usual / 2 : m.dear_headquarters_extension() ? half_as_much_again(usual)
        : usual;
}
} // namespace extension
void fill_extension(gui::Window& w) {
    using namespace extension;
    Game& g = game();
    TownViewState& state = town_view_state();
    const int32_t level = own_company(g).level();
    hide_range(w, kPictures, kLogosEnd);
    for (const int32_t id : kTexts) w.show(id, level < kLevels);
    state.extension_cost = cost(g, level);
    if (level >= 1 && level < kLevels) {
        const Level& next = kNext[level - 1];
        for (int32_t i = 0; i < next.count; ++i) show_phrase(w, kTexts[i], next.first_phrase + i);
        for (int32_t i = next.count; i < kAdvantages; ++i) w.hide_now(kTexts[i]);
        for (int32_t i = 0; i < next.count; ++i) w.set_picture(kPictures + i, next.pictures[i]);
        show_range(w, kPictures, kPictures + next.count);
    }
    if (level >= kLevels || (state.settings.has_most_headquarters && level >= state.settings.most_headquarters)) hide_all(w, {kExtend, kCost, kHours});
    else {
        show_all(w, {kExtend, kCost, kHours});
        show_price(w, kCost, state.extension_cost);
        show_count(w, kHours, 4, text_id::kHourSign);
    }
    show_levels(g, w);
}
void on_headquarters_extension_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    Game& g = game();
    if (note == gui::Note::Button) {
        if (id == kHelp) help(g, "hq_ausbauen.txt", text_id::kHeadquarters);
        if (id != extension::kExtend) return;
        Company& own = own_company(g);
        Building& house = *own.headquarters();
        if (house.hours_of_work()) return;
        const int32_t cost = town_view_state().extension_cost;
        if (!own.pay(Expense::Headquarters, float(cost), true, kAll)) return refuse_for_money(g);
        house.price() = cost;
        missions(g).note(Mission::ExtendHeadquarters);
        g.played_city().start_work(house, Work::Headquarters, house.company(), BuildingType::Any, -1);
        tell_main_window(g, kExtensionBegan);
        Missions& m = missions(g);
        for (int32_t* const counter : {&m.free_headquarters_extension(), &m.cheap_headquarters_extension(), &m.dear_headquarters_extension()}) if (*counter) {
            --*counter;
            break;
        }
    } else if (note == gui::Note::Answer) {
        if (id == kPageLeft) {
            if (g.main_window()) tell_main_window(g, kPageLeft);
        } else if ((id == kRewarded || id == kPunished) && own_company(g).headquarters()) fill_extension(w); // another price
    }
}

// ---- the syndicate: what the user's people do to others -------------------------------------------------------------------------
namespace syndicate {
enum { kTarget = 8026, kNext, kBefore, kVisit, kPlace = 8093, kTasks, kRecruit };
enum { kThugs = 8068, kThugPrice, kTrainThugs, kGangsters = 8050, kGangsterPrice, kTrainGangsters };
// Every company has 41 places: restaurants, warehouses and the headquarters.
constexpr int32_t kWarehouses = 20, kHeadquarters = 40, kPlaces = 41;
static PriceRule thug_rule(Game& g) { return {missions(g).free_thug_training(), missions(g).dear_thug_training()}; }
static PriceRule gangster_rule(Game& g) { return {missions(g).free_gangster_training(), missions(g).dear_gangster_training()}; }

static void show_target(Game& g, gui::Window& w) {
    TownViewState& state = town_view_state();
    auto& t = state.target;
    std::fill_n(t.counts, std::size(t.counts), 0);
    t.tasks[0] = 0;
    bool found = t.count > 0;
    for (const int32_t id : {int32_t(kTasks), int32_t(kVisit), int32_t(kPlace)}) w.show(id, found);
    if (found) found = own_company(g).staff_report_for(*g.company_or_none(t.company), t.place, t.counts, t.tasks);
    if (!found) print(w, kTarget, "0/0");
    else {
        print(w, kTarget, "%d/%d", t.number, t.count);
        Company& c = *g.company_or_none(t.company);
        if (t.place < kWarehouses) {
            t.restaurant = c.restaurants().at<Restaurant>(t.place);
            w.set_text(kPlace, t.restaurant->name());
        } else if (t.place < kHeadquarters - 1) w.set_text(kPlace, c.warehouses().at<Warehouse>(t.place - kWarehouses)->name());
        else print(w, kPlace, "%s %s", texts()[text_id::kHeadquarters], c.name()); // also for the last warehouse
    }
    w.show(kVisit, bool(t.restaurant));                     // the last restaurant, even if this is something else
    constexpr int32_t kCounts[][2] = {{8049, 0}, {8044, 2}, {8045, 4}, {8046, 6}, {8048, 1}, {8037, 3}, {8039, 5}, {8041, 7}};
    for (const auto& [id, count] : kCounts) show_number(w, id, t.counts[count]);
    w.set_text(kTasks, t.tasks);
}
static void show_training(gui::Window& w, int32_t (&ids)[3], int32_t price, PriceRule rule, int32_t phrase, int32_t next_level) {
    if (price == -1) return hide_all(w, {ids[0], ids[1], ids[2]});
    print(w, ids[0], "%s %d", texts()[phrase], next_level);
    show_price(w, ids[1], rule.applied_to(price));
}
static void show_people(Game& g, gui::Window& w) {
    Company& own = own_company(g);
    int32_t thugs[] = {kThugs, kThugPrice, kTrainThugs}, gangsters[] = {kGangsters, kGangsterPrice, kTrainGangsters};
    show_training(w, thugs, own.thug_training_price(), thug_rule(g), text_id::kThugLevel, own.thug_level() + 1);
    show_training(w, gangsters, own.gangster_training_price(), gangster_rule(g), text_id::kGangsterLevel, own.gangster_level() + 1);
    constexpr struct { int32_t id; Role role; Trait trait; } kTraits[] = {{8055, Role::Thug, Trait::Success}, {8054, Role::Thug, Trait::Strength},
        {8056, Role::Thug, Trait::Health},
        {8061, Role::Gangster, Trait::Success}, {8060, Role::Gangster, Trait::Strength}, {8062, Role::Gangster, Trait::Health}};
    for (const auto& t : kTraits) show_number(w, t.id, own.trait(t.role, t.trait));
    show_hired_criminals(w);
    show_target(g, w);
}
static void show_neighbour(Game& g, gui::Window& w, int32_t step) { // the next target, or the one before
    auto& t = town_view_state().target;
    if (t.count <= 1) return;
    t.number += step;
    if (t.number > t.count) t.number = 1;
    else if (t.number == 0) t.number = t.count;
    constexpr int32_t kEverywhere = kPlaces * kCompanies + 1;
    int32_t tried = 0;
    do {
        ++tried;
        t.place += step;
        if (t.place >= kPlaces) {
            t.place = 0;
            if (++t.company == kCompanies) t.company = 0;
        } else if (t.place < 0) {
            t.place = kPlaces - 1;
            if (--t.company == -1) t.company = kCompanies - 1;
        }
    } while (!is_attack_target(g, t.place, t.company) && tried < kEverywhere);
    if (tried == kEverywhere) fill_syndicate(w);                   // they are all gone
    else show_target(g, w);
}
static void train(Game& g, gui::Window& w, int32_t price, PriceRule rule, void (Company::*train)()) {
    Company& own = own_company(g);
    if (!own.pay(Expense::Crime, float(rule.applied_to(price)), true, kAll)) return refuse_for_money(g, text_id::kGuardsTitle);
    rule.use_up();
    (own.*train)();
    show_people(g, w);
}
} // namespace syndicate
void fill_syndicate(gui::Window& w) {
    Game& g = game();
    auto& t = town_view_state().target;
    t.place = t.company = -1;
    t.restaurant = nullptr;
    t.count = count_attack_targets(g, t.place, t.company);
    t.number = 1;
    syndicate::show_people(g, w);
}
void on_syndicate_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    using namespace syndicate;
    Game& g = game();
    const auto& t = town_view_state().target;
    if (note == gui::Note::Button) switch (id) {
    case kHelp: help(g, "hq_syndikat.txt", text_id::kSyndicate); break;
    case kNext: show_neighbour(g, w, 1); break;
    case kBefore: show_neighbour(g, w, -1); break;
    case kVisit: if (t.restaurant) tell_main_window(g, kEnterRestaurant, address_of(t.restaurant.get())); break;
    case kTrainGangsters: train(g, w, own_company(g).gangster_training_price(), gangster_rule(g), &Company::train_gangsters); break;
    case kTrainThugs: train(g, w, own_company(g).thug_training_price(), thug_rule(g), &Company::train_thugs); break;
    case kRecruit: tell_main_window(g, kRecruitCriminals); break;
    default: break;
    } else if (note == gui::Note::Answer) {
        if (id == kPeopleMoved) {
            if (is_attack_target(g, t.place, t.company)) show_people(g, w);
            else fill_syndicate(w);
        } else if (id == kPageLeft && g.main_window()) tell_main_window(g, kPageLeft);
    }
}

// ---- facts, and who pays for protection --------------------------------------------------------------------------------------------
namespace information {
enum { kName = 1307, kLogo = 9200, kPayerLogos, kScrollBar = 9140 };
constexpr int32_t kRows = 4;
constexpr struct { int32_t button, name, demand, price; } kPayers[kRows] = {{9098, 9110, 9111, 9112}, {9128, 9129, 9130, 9131}, {9132, 9133, 9134, 9135},
    {9136, 9137, 9138, 9139}};

static bool is_payer(Game& g, int32_t company) { return company != g.own_player_company() && town_view_state().payers.prices[company]; }
static int32_t count_payers(Game& g) {
    auto& p = town_view_state().payers;
    int32_t count = 0;
    for (int32_t i = 0; i < kCompanies; ++i) {
        Company* const c = g.company_or_none(i);
        p.prices[i] = c ? c->protection_price()[g.own_player_company()] : 0;
        count += p.prices[i] > 0;
    }
    return count;
}
static void show_payers(Game& g, gui::Window& w, int32_t first, int32_t count) {
    auto& p = town_view_state().payers;
    if (count <= kRows) first = 0;
    else count = kRows;
    for (int32_t row = 0; row < kRows; ++row) {
        w.hide_now(kPayers[row].button);
        w.hide_now(kPayerLogos + row);
    }
    for (int32_t i = first, row = 0; i < kCompanies && row != count; ++i) {
        if (!is_payer(g, i)) continue;
        Company& c = *g.company_or_none(i);
        w.set_text_colour(kPayers[row].name, c.colour());
        w.set_text(kPayers[row].name, c.name());
        show_number(w, kPayers[row].price, p.prices[i]);
        set_company_logo(w, kPayerLogos + row, c);
        w.show(kPayerLogos + row, true);
        w.show(kPayers[row].button, true);
        w.press(kPayers[row].button, p.protects[i]);
        ++row;
    }
}
static int32_t payer_in(Game& g, int32_t row) {             // the company in this row. Without one the original's result: how many there are
    int32_t count = 0;
    for (int32_t i = town_view_state().payers.first; i < kCompanies; ++i) if (is_payer(g, i) && count++ == row) return i;
    return count;
}
static void show_facts(Game& g, gui::Window& w) {
    enum { kLevel = 9076, kRestaurants = 9081, kIncome, kGuards = 9088, kThugs = 9090, kGangsters, kAnnoyances = 9186, kAttacks, kFights = 9194, kPoliceCalls,
           kGangstersLost = 9198, kGangstersArrested, kWarehouses = 9206 };
    Company& own = own_company(g);
    const struct { int32_t id, value; } kFacts[] = {
        {kAnnoyances, own.annoyances()}, {kAttacks, own.bombs_set() + own.attacks()}, {kFights, own.fights()}, {kPoliceCalls, own.police_calls()},
        {kGangstersLost, own.gangsters_lost()}, {kGangstersArrested, own.gangsters_arrested()}, {kRestaurants, own.restaurants().live},
        {kWarehouses, own.warehouses().live}
        };
    for (const auto& f : kFacts) show_number(w, f.id, f.value);
    show_amount(w, kIncome, own.income(kAll, kAll, kAll));
    show_number(w, kLevel, g.played_city().headquarters_level()[own.number()]);
    Building* const house = own.headquarters().get();
    constexpr struct { int32_t id; Role role; } kDefenders[] = {{kGuards, Role::Guard}, {kThugs, Role::Thug}, {kGangsters, Role::Gangster}};
    for (const auto& d : kDefenders) show_number(w, d.id, house ? house->count_visitors(d.role) : 0);
    const int32_t count = count_payers(g);
    show_payers(g, w, town_view_state().payers.first, count);
}
} // namespace information
void fill_headquarters(gui::Window& w) {
    using namespace information;
    Game& g = game();
    auto& p = town_view_state().payers;
    Company& own = own_company(g);
    Building& house = *own.headquarters();
    window_ports().sound().play_building(int32_t(BuildingType::Headquarters), own.level());
    Company& owner = *g.company_or_none(house.company());
    for (int32_t i = 0; i < kCompanies; ++i) {
        Company* const c = g.company_or_none(i);
        p.protects[i] = c ? c->protects()[owner.number()] : 0;
    }
    w.set_text(kName, owner.name());
    show_logo(w, kLogo, &owner);
    show_facts(g, w);
    hide_range(w, kPayerLogos, kPayerLogos + kRows);
    for (const auto& row : kPayers) hide_all(w, {row.button, row.name, row.demand, row.price});
    w.hide_now(kScrollBar);
    p.first = 0;
    const int32_t count = count_payers(g);
    for (int32_t row = 0; row < std::min(count, kRows); ++row)
        show_all(w, {kPayerLogos + row, kPayers[row].button, kPayers[row].name, kPayers[row].demand, kPayers[row].price});
    if (count > kRows) {
        w.show(kScrollBar, true);
        set_scroll_bar(w, kScrollBar, kCompanies - kRows, 0);
    }
    show_payers(g, w, p.first, count);
}
void on_headquarters_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    using namespace information;
    Game& g = game();
    auto& p = town_view_state().payers;
    switch (note) {
    case gui::Note::Button: {
        if (id == kHelp) help(g, "hq_info.txt", text_id::kHeadquarters);
        const auto* const row = std::ranges::find(kPayers, id, [](const auto& r) { return r.button; });
        if (row == std::end(kPayers)) break;
        const int32_t payer = payer_in(g, int32_t(row - kPayers)), own = g.own_player_company();
        if (value == 1) g.company_or_none(payer)->start_protection(own);
        else g.company_or_none(payer)->end_protection(own, own, true);
        p.protects[payer] = value == 1;
        break;
    }
    case gui::Note::Slider: if (id == kScrollBar) p.first = int32_t(value) / kSliderStep; break;
    case gui::Note::SliderChanged: {
        if (id != kScrollBar) break;
        int32_t count = 0;
        for (int32_t i = 0; i < kCompanies; ++i) if (Company* const c = g.company_or_none(i)) count += c->protection_price()[g.own_player_company()] > 0;
        show_payers(g, w, int32_t(value) / kSliderStep, count);
        break;
    }
    case gui::Note::Answer:
        if (id == kPeopleMoved && own_company(g).headquarters()) show_facts(g, w);
        else if (id == kPageLeft && g.main_window()) tell_main_window(g, kPageLeft);
        break;
    default: break;
    }
}

// ---- guards --------------------------------------------------------------------------------------------------------------------------
namespace guards {
enum { kTrain = 8013, kHealth = 8020, kStrength = 8039, kSuccess, kInside = 8025, kWage = 8052, kAllWages = 8056, kCount = 8058, kTrainText, kTrainPrice,
    kLevel = 8066, kDismissOne, kHireOne, kScrollBar = 8105, kUnemployed = 8124, kNextLevel = 8159 };
constexpr int32_t kRows = 8;
constexpr struct { int32_t name, count, fewer, more; } kPlaces[kRows] = {{8107, 8127, 8125, 8126}, {8128, 8130, 8129, 8131}, {8132, 8134, 8133, 8135},
    {8136, 8138, 8137, 8139},
    {8140, 8142, 8141, 8143}, {8144, 8146, 8145, 8147}, {8148, 8150, 8149, 8151}, {8152, 8154, 8153, 8155}};

static void show_training(Game& g, gui::Window& w) {
    Company& own = own_company(g);
    const int32_t house = g.played_city().headquarters_level()[own.number()], level = own.guard_level();
    show_number(w, kLevel, level);
    show_number(w, kSuccess, own.trait(Role::Guard, Trait::Success));
    show_number(w, kStrength, own.trait(Role::Guard, Trait::Strength));
    show_number(w, kHealth, own.trait(Role::Guard, Trait::Health));
    const bool possible = house >= 3 && level != 3 && (level != 2 || house >= 4);
    for (const int32_t id : {kTrainText, kTrainPrice, kNextLevel, kTrain}) {
        if (possible) w.show(id, true);
        else w.hide_now(id);
    }
    print(w, kNextLevel, "%s %d", texts()[text_id::kLevel], level + 1);
    const int32_t price = own.guard_training_price();
    show_price(w, kTrainPrice, missions(g).dear_guard_training() ? half_as_much_again(price) : price);
}
static void show_staff(Game& g, gui::Window& w) {
    Company& own = own_company(g);
    const int32_t talent = g.player_of(own).talent(Talent::Guard), count = own.available(int32_t(Role::Guard));
    const int32_t wage = guard_wage(talent);
    show_number(w, kWage, wage);
    show_number(w, kAllWages, wage * count);
    show_number(w, kCount, count);
    const auto show_free = [&](int32_t id, int32_t n) {
        w.set_text_colour(id, warning_if(n == 0));
        show_number(w, id, n);
    };
    show_free(kUnemployed, count_unemployed(g, Role::Guard));
    show_free(kInside, own.headquarters()->count_visitors(Role::Guard));
}
static void show_places(Game& g, gui::Window& w, int32_t first) {
    Company& own = own_company(g);
    const int32_t count = own.restaurants().live;
    if (count <= kRows) first = 0;
    for (int32_t row = 0; row < std::min(count, kRows); ++row) {
        Restaurant& r = *own.restaurants().at<Restaurant>(first + row);
        w.set_text(kPlaces[row].name, r.name());
        const int32_t here = own.guards_of(&r, Role::Guard);
        w.set_text_colour(kPlaces[row].count, warning_if(here == 0));
        show_number(w, kPlaces[row].count, here);
    }
}
static void move_guard(Game& g, gui::Window& w, int32_t row, bool more) {
    const int32_t first = town_view_state().first_guarded;
    Company& own = own_company(g);
    Restaurant& r = *own.restaurants().at<Restaurant>(first + row);
    Rivals& rivals = *g.rivals();
    if (!(more ? rivals.place_guard(own, r) : rivals.withdraw_guard(own, r)))
        refuse(g, kAttention, more ? text_id::kNoGuardAtHeadquarters : text_id::kNoGuardInRestaurant);
    else show_places(g, w, first);
}
} // namespace guards
void fill_guards(gui::Window& w) {
    using namespace guards;
    Game& g = game();
    int32_t& first = town_view_state().first_guarded;
    show_staff(g, w);
    show_training(g, w);
    const int32_t count = own_company(g).restaurants().live;
    for (const auto& row : kPlaces) show_all(w, {row.name, row.count, row.fewer, row.more});
    w.show(kScrollBar, true);
    if (count <= kRows) {
        if (count) w.hide_now(kScrollBar);
        for (int32_t row = kRows - 1; row >= count; --row) hide_all(w, {kPlaces[row].name, kPlaces[row].count, kPlaces[row].fewer, kPlaces[row].more});
        if (!count) {
            w.hide_now(kScrollBar);
            return;
        }
    } else {
        first = 0;
        set_scroll_bar(w, kScrollBar, count - kRows, first);
    }
    show_places(g, w, first);
}
void on_guards_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    using namespace guards;
    Game& g = game();
    int32_t& first = town_view_state().first_guarded;
    switch (note) {
    case gui::Note::Button:
        if (id == kHelp) help(g, "hq_wachen.txt", text_id::kGuards);
        else if (id == kTrain) {
            if (own_company(g).buy_guard_training()) show_training(g, w);
            else refuse_for_money(g, text_id::kGuardsTitle);
        } else if (id == kDismissOne) {
            Company& own = own_company(g);
            if (own.headquarters()->count_visitors(Role::Guard) < 1) refuse(g, kAttention, text_id::kNoGuardAtHeadquarters);
            else if (Person* const p = own.headquarters()->visitor_with(Role::Guard)) {
                own.dismiss(p->id());
                show_staff(g, w);
            }
        } else if (id == kHireOne) {
            if (count_unemployed(g, Role::Guard) < 1) refuse(g, kAttention, text_id::kNoGuardIsFree);
            else if (Person* const p = find_unemployed(g, Role::Guard)) {
                own_company(g).hire(p->id(), Role::Guard);
                show_staff(g, w);
            }
        } else for (int32_t row = 0;
        row < kRows;
        ++row) if (id == kPlaces[row].fewer || id == kPlaces[row].more) move_guard(g, w, row, id == kPlaces[row].more);
        break;
    case gui::Note::Slider: if (id == kScrollBar) first = int32_t(value) / kSliderStep; break;
    case gui::Note::SliderChanged: if (id == kScrollBar) show_places(g, w, int32_t(value) / kSliderStep); break;
    case gui::Note::Answer:
        if (id == kPeopleMoved && own_company(g).headquarters()) show_staff(g, w);
        else if (id == kPageLeft && g.main_window()) tell_main_window(g, kPageLeft);
        break;
    default: break;
    }
}
} // namespace pc2::sim
