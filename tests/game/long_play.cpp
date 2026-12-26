// Plays long games as fast as the computer can and writes down how they go: one line of JSON for every played day. A simulated user rents,
// furnishes, hires, invents, advertises, commits crimes and opens every page. See docs/testing.md; long_play.py runs many of them.
//   long_play GAME_DIR [--name value ...]     GAME_DIR -: the one in PC2_GAME_DIR
#include <array>
#include <cmath>
#include <cstring>
#include <format>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <unistd.h>
#include <utility>
#include "core/log.h"
#include "game/save_format.h"
#include "sim/account.h"
#include "sim/clock.h"
#include "sim/image.h"
#include "sim/list.h"
#include "sim/map.h"
#include "sim/recipe.h"
#include "sim/score.h"
#include "sim/warehouse.h"
#include "original.h"
#include "patient_mind.h"
#include "user.h"

using namespace pc2;
using namespace pc2::live;
namespace fs = std::filesystem;
namespace {
constexpr int kStepsOfHour = 12, kStepsOfDay = 24 * kStepsOfHour;

struct Options {
    fs::path game_dir, work, load, save_to, out;                // out: the lines, otherwise on the standard output
    std::string code = "alone";                                 // alone: the game as it is; native: native code in the original program; original: only its own code
    std::string city = "ber", user = "both", end = "none";      // user: none, owner, visitor, both. end: none, win, lose, bankrupt, quit
    int mission = -1;                                           // of the campaign; -1: a free game
    int missions = 1;                                           // so many one after the other, with end = win
    int rivals = 2, headquarters = 3, difficulty = 3, population = 250, has_missions = 1;
    int days = 4, every = 3;                                    // hours between two visits of the user
    int presses = 40;                                           // of the visitor each time
    int money = 0;                                              // the user's cash never falls below it; 0: as it goes
    int reload = 0;                                             // hours between saving and loading again; 0: never
    int autosave = 0;                                           // minutes; 0: as the game wants it
    double speed = 0;                                           // 0: as fast as possible
    uint32_t seed = 1;
    std::string llm, thinking, model, players = "all";          // "claude", "codex", or address of a language model for the computer players; its key is in PC2_LLM_KEY
    int context = 0;                                            // of a conversation; -1: every question is a new one
    int patient = 1, requests_a_day = -1;                      // patient: the computer players wait for the answers, as if the game ran at normal speed
};

bool read_options(int argc, char** argv, Options& o) {
    if (argc < 2) return false;
    o.game_dir = argv[1];
    if (o.game_dir == "-") o.game_dir = std::getenv("PC2_GAME_DIR") ? std::getenv("PC2_GAME_DIR") : "";
    std::map<std::string, std::function<void(const std::string&)>> known;
    const auto text = [&](const char* name, std::string& to) { known[name] = [&to](const std::string& v) { to = v; }; };
    const auto path = [&](const char* name, fs::path& to) { known[name] = [&to](const std::string& v) { to = v; }; };
    const auto number = [&](const char* name, int& to) { known[name] = [&to](const std::string& v) { to = std::stoi(v); }; };
    path("--work", o.work); path("--load", o.load); path("--save-to", o.save_to); path("--out", o.out);
    text("--llm", o.llm); text("--thinking", o.thinking); text("--model", o.model); number("--context", o.context); text("--players", o.players); number("--patient", o.patient); number("--requests", o.requests_a_day);
    text("--code", o.code); text("--city", o.city); text("--user", o.user); text("--end", o.end);
    number("--mission", o.mission); number("--missions", o.missions); number("--rivals", o.rivals); number("--headquarters", o.headquarters);
    number("--difficulty", o.difficulty); number("--population", o.population); number("--has-missions", o.has_missions); number("--days", o.days);
    number("--every", o.every); number("--presses", o.presses); number("--money", o.money); number("--reload", o.reload); number("--autosave", o.autosave);
    known["--seed"] = [&](const std::string& v) { o.seed = uint32_t(std::stoul(v)); };
    known["--speed"] = [&](const std::string& v) { o.speed = std::stod(v); };
    for (int i = 2; i + 1 < argc; i += 2) {
        const auto k = known.find(argv[i]);
        if (k == known.end()) { std::fprintf(stderr, "unknown option %s\n", argv[i]); return false; }
        k->second(argv[i + 1]);
    }
    return argc % 2 == 0;
}

// ---- what is written down ------------------------------------------------------------------------------------------------------------
class Json {
    std::string text_ = "{";
    void name(std::string_view n) { if (text_.back() != '{' && text_.back() != '[') text_ += ','; if (!n.empty()) text_ += std::format("\"{}\":", n); }
public:
    Json& put(std::string_view n, double v) { name(n); text_ += std::isfinite(v) ? std::format("{}", std::round(v * 100) / 100) : "null"; return *this; }
    Json& put(std::string_view n, std::string_view v) { name(n); text_ += '"'; for (const char c : v) { if (c == '"' || c == '\\') text_ += '\\'; text_ += c == '\n' ? ' ' : c; } text_ += '"'; return *this; }
    Json& open(std::string_view n, char bracket) { name(n); text_ += bracket; return *this; }
    Json& close(char bracket) { text_ += bracket; return *this; }
    std::string take() { return text_ + "}"; }
};
double memory_mb() { // of the process
    long pages = 0, resident = 0;
    if (FILE* const f = std::fopen("/proc/self/statm", "r")) { if (std::fscanf(f, "%ld %ld", &pages, &resident) != 2) resident = 0; std::fclose(f); }
    return double(resident) * double(sysconf(_SC_PAGESIZE)) / 1e6;
}
double cpu_seconds() {
    rusage u{};
    getrusage(RUSAGE_SELF, &u);
    return double(u.ru_utime.tv_sec + u.ru_stime.tv_sec) + double(u.ru_utime.tv_usec + u.ru_stime.tv_usec) / 1e6;
}
double real_seconds() { return std::chrono::duration<double>(live::clock::now().time_since_epoch()).count(); }

// Everything at the end of a day, on the thread of the windows. Functions are called by their number, so the original's own run with --code original.
void describe_restaurant(Json& j, Restaurant& r) {
    const uint32_t self = sim::address_of(&r);
    int guests = 0, open = 0;
    double sales = 0;
    for (int type = 0; type < sim::kGuestGroups; ++type) for (int slot = 0; slot < sim::kSlots; ++slot) { guests += r.guests_yesterday()[type][slot]; sales += r.sales_yesterday()[type][slot]; }
    int rating = 0, price = 0, menu = 0, staff = 0, room = 0;
    for (uint32_t type = 0; type < uint32_t(sim::kGuestGroups); ++type) {
        rating += int32_t(guest::thiscall(0x47a3b0, self, {type, 1}));
        menu += int32_t(guest::thiscall(0x478320, self, {type}));
        price += int32_t(guest::thiscall(0x4783c0, self, {type}));
        staff += int32_t(guest::thiscall(0x4787f0, self, {type}));
        room += int32_t(guest::thiscall(0x478be0, self, {type}));
    }
    int no_seat = 0, waited = 0, sold_out = 0;
    for (int slot = 0; slot < sim::kSlots; ++slot) { const auto& s = r.reports()[slot]; no_seat += s.no_seat; waited += s.waited_too_long; sold_out += s.sold_out; }
    for (int hour = 0; hour < 24; ++hour) open += r.open_hours()[hour];
    j.open("", '{').put("city", r.city()).put("guests", guests).put("sales", sales).put("rating", rating / 8.0).put("menu_rating", menu / 8.0).put("price_rating", price / 8.0);
    j.put("staff_rating", staff / 8.0).put("room_rating", room / 8.0).put("staff", r.staff().count).put("furniture", r.furniture().count).put("size", r.size()).put("stars", r.stars());
    j.put("margin", r.margin_percent()).put("rent", r.rent()).put("open", open).put("no_seat", no_seat).put("waited", waited).put("sold_out", sold_out).put("victims", r.victims()).put("served", r.served().count).close('}');
}
void describe_company(Json& j, sim::Game& g, Company& c) {
    j.open("", '{').put("name", c.name()).put("score", c.scores().count ? c.scores().at<sim::Score>(c.scores().count - 1)->sums.total : 0).put("number", c.number()).put("is_user", c.number() == g.own_company()).put("money", c.money()).put("restaurants", c.restaurants().count).put("warehouses", c.warehouses().count);
    j.put("recipes", c.recipes().count).put("campaigns", c.campaigns().count).put("criminals", c.staff().count).put("headquarters", c.headquarters() ? 1 : 0);
    j.put("annoyances", c.annoyances()).put("attacks", c.attacks()).put("fights", c.fights()).put("police_calls", c.police_calls()).put("gangsters_lost", c.gangsters_lost());
    j.put("gangsters_arrested", c.gangsters_arrested()).put("bombs_set", c.bombs_set()).put("kills", c.kills()).put("contests_won", c.contests_won()).put("contests_started", c.contests_started());
    j.put("reputation", c.reputation()).put("guard_level", c.guard_level()).put("thug_level", c.thug_level()).put("gangster_level", c.gangster_level()).put("hours_in_debt", c.hours_in_debt());
    if (sim::Rival& r = g.rivals()->rival(c.player()); r.exists()) j.put("state", int(r.state())).put("anger", r.anger()).put("boldness", r.boldness()).put("plan", int(r.intentions()[0].plan)).put("sleeps_until", r.sleeps_until()).put("is_computer", r.is_computer());
    // Of the day that is over: income and expenses by kind, of the company and its restaurants together.
    std::array<double, sim::kIncomes> income{};
    std::array<double, sim::kExpenses> expenses{};
    const int32_t yesterday = g.clock().days - 1;
    const auto add = [&](sim::List& accounts) {
        for (int32_t i = 0; i < accounts.count; ++i) {
            auto& a = *accounts.at<sim::Account>(i);
            if (a.day() != yesterday) continue;
            for (int k = 0; k < sim::kIncomes; ++k) income[size_t(k)] += a.income()[k];
            for (int k = 0; k < sim::kExpenses; ++k) expenses[size_t(k)] += a.expenses()[k];
        }
    };
    add(c.accounts());
    for (int32_t i = 0; i < c.restaurants().count; ++i) add(c.restaurants().at<Restaurant>(i)->accounts());
    j.open("income", '[');
    for (const double v : income) j.put("", v);
    j.close(']').open("expenses", '[');
    for (const double v : expenses) j.put("", v);
    j.close(']').open("places", '[');
    for (int32_t i = 0; i < c.restaurants().count; ++i) describe_restaurant(j, *c.restaurants().at<Restaurant>(i));
    j.close(']').close('}');
}
std::string describe_day(sim::Game& g) {
    Json j;
    j.put("day", g.clock().days).put("year", g.clock().year).put("quarter", g.clock().shown_quarter);
    std::array<int, 64> roles{};
    int unemployed = 0;
    for (int32_t i = 0; i < g.people().count; ++i) if (const uint32_t r = uint32_t(g.people().at<Person>(i)->role()); r < roles.size()) ++roles[r];
    for (int32_t i = 0; i < g.staff().count; ++i) unemployed += g.staff().at<sim::Employee>(i)->company() == -1;
    j.put("hours", g.clock().total_hours).put("rivals_paused", g.rivals()->is_paused()).put("pause_wanted", g.rivals()->pause_wanted());
    j.put("people", g.people().count).put("employees", g.staff().count).put("unemployed", unemployed).put("cars", g.cars().count).open("roles", '[');
    for (const int n : roles) j.put("", n);
    j.close(']').open("cities", '[');
    for (int32_t i = 0; i < g.cities().count; ++i) {
        auto& c = *g.cities().at<sim::City>(i);
        int violations = 0;
        for (int v = 0; v < sim::City::kViolations; ++v) violations += c.violations()[v].all;
        j.open("", '{').put("name", c.short_name()).put("buildings", c.buildings().count).put("applicants", c.applicants().count).put("killed", c.people_killed()).put("jailed", c.gangsters_jailed());
        j.put("fire_bombs", c.fire_bombs()).put("police", c.police_stations()).put("violations", violations).put("contest_hours", c.contest_hours()).close('}');
    }
    j.close(']').open("companies", '[');
    for (int32_t i = 0; i < sim::kCompanies; ++i) if (Company* const c = g.company(i).get()) describe_company(j, g, *c);
    j.close(']');
    sim::Goals& goals = *g.player(0)->tasks();
    j.put("won", goals.is_won()).put("hours_left", goals.hours_left());
    return j.put("memory", memory_mb()).put("cpu", cpu_seconds()).put("time", real_seconds()).take();
}

// ---- somebody who runs a business -------------------------------------------------------------------------------------------------------
class Owner {
    User& user_;
    using View = sim::Game::View;
    static Company& own() { sim::Game& g = *running_game(); return *g.company(g.own_company()); }
    static int32_t own_number() { return running_game()->own_company(); }
    template <class F> static auto get(F f) { return MainThread::get(f); }
    // Buildings of the city that fit, by position.
    static std::vector<int32_t> buildings(const std::function<bool(Building&)>& fits) {
        return get([&] {
            std::vector<int32_t> found;
            sim::List& all = running_game()->played_city().buildings();
            for (int32_t i = 0; i < all.count; ++i) if (auto* const b = all.at<Building>(i); b && fits(*b)) found.push_back(i);
            return found;
        });
    }
    bool look_at_building(int32_t position) {
        Building* const b = get([&] { return running_game()->played_city().buildings().at<Building>(position); });
        return b && user_.look_at(*b);
    }
    int32_t pick(const std::vector<int32_t>& from) { return from[size_t(user_.draw(0, int(from.size()) - 1))]; }
public:
    std::map<std::string, int> done;
    explicit Owner(User& u) : user_(u) {}

    static int restaurants() { return get([] { return own().restaurants().count; }); }
    static double money() { return get([] { return own().money(); }); }
    static int level() { return get([] { sim::Game& g = *running_game(); return g.played_city().headquarters_level()[g.own_company()]; }); }

    void rent() {
        enum { kTab = 1026, kRestaurants = 1263, kNext = 1276, kRent = 1103 };
        const int before = restaurants();
        if (!user_.go(View::CityView) || !user_.open_tab(kTab)) return;
        user_.press_in_page(kRestaurants);
        for (int i = user_.draw(0, 6); i > 0; --i) user_.press_in_page(kNext);
        user_.press_in_page(kRent);
        user_.answer(true);
        done["rented"] += restaurants() - before;
    }
    // On an ordinary house. kind: 0 restaurant, 1 warehouse, 2 headquarters, 3 police station.
    void build(int kind) {
        enum { kBuild = 8003, kKinds = 8040 };
        const auto houses = buildings([](Building& b) { return b.type() == BuildingType::Residence && b.company() == -1 && b.for_sale() && !b.hours_of_work(); });
        if (houses.empty() || !look_at_building(pick(houses)) || !user_.press_in_page(kBuild)) return;
        const auto is_there = [] { return get([] { sim::List& all = running_game()->played_city().buildings(); int n = 0; for (int32_t i = 0; i < all.count; ++i) n += all.at<Building>(i)->hours_of_work() > 0; return n; }); };
        const int before = is_there();
        user_.press_in_page(kKinds + kind);
        user_.answer(true);
        done[std::array{"built restaurant", "built warehouse", "built headquarters", "built police station"}[size_t(kind)]] += is_there() > before;
    }
    // By hand: takes pieces from the shelves and puts them where they fit.
    void place_furniture(int32_t restaurant, int pieces) {
        enum { kTab = 1014, kChairs = 1012, kTables = 1013, kOvens = 1414, kPieces = 1430 };
        if (!user_.enter(own_number(), restaurant) || !user_.open_tab(kTab)) return;
        const auto count = [&] { return get([&] { Restaurant* const r = own().restaurants().at<Restaurant>(restaurant); return r ? r->furniture().count : 0; }); };
        const int before = count();
        for (const int shelf : {int(kOvens), int(kTables), int(kChairs)}) {
            user_.press_in_page(shelf);
            if (!user_.press_in_page(kPieces + user_.draw(0, 11))) continue;
            for (int i = 0, placed = 0; i < 60 && placed < pieces; ++i) {
                const int x = user_.draw(40, 550), y = user_.draw(60, 520);
                win32::post_mouse_move(x, y);
                MainThread::passes(3);
                if (!get([] { return running_game()->can_be_placed(); })) continue;
                user_.click(x, y);
                ++placed;
            }
            user_.press_in_page(shelf);
        }
        done["placed furniture"] += std::max(0, count() - before);
    }
    void furnish(int32_t restaurant) {
        enum { kTab = 1018, kNextColour = 1029, kNextStyle = 8006, kNextOvens = 8009, kArchitects = 8010, kFurnish = 8014 };
        if (level() > 0 && user_.enter(own_number(), restaurant) && user_.open_tab(kTab)) {
            for (const int id : {int(kNextColour), int(kNextStyle), int(kNextOvens)}) for (int i = user_.draw(0, 3); i > 0; --i) user_.press_in_page(id);
            user_.press_in_page(kArchitects + user_.draw(0, 2));
            if (user_.press_in_page(kFurnish)) ++done["furnished"];
            user_.answer(false);
        } else {                                                // without headquarters there is no decorator: the computer player who works for the user
            MainThread::run([&] {
                sim::Game& g = *running_game();
                constexpr uint32_t kHisChoice = uint32_t(-1);
                if (Restaurant* const r = own().restaurants().at<Restaurant>(restaurant))
                    guest::thiscall(0x4fb660, sim::address_of(g.rivals().get()), {uint32_t(g.user()), sim::address_of(r), uint32_t(user_.dice() % 4), kHisChoice, kHisChoice, kHisChoice});
            });
            ++done["furnished by hand"];
        }
    }
    // trade: a Profession. For slots of three hours.
    void hire(int32_t restaurant, int trade, std::initializer_list<int> slots) {
        enum { kTab = 1013, kHire = 9011, kTrades = 8100, kTake = 1166, kNext = 1121, kPlan = 8008 };
        constexpr int kSlider[] = {8021, 8019, 8020, 8022};
        if (!user_.enter(own_number(), restaurant) || !user_.open_tab(kTab) || !user_.press_in_page(kHire)) return;
        user_.answer(false);
        const auto count = [&] { return get([&] { Restaurant* const r = own().restaurants().at<Restaurant>(restaurant); return r ? r->staff().count : 0; }); };
        const int before = count();
        for (const int slot : slots) {
            user_.press_in_page(kTrades + trade);
            for (int i = user_.draw(0, 3); i > 0; --i) user_.press_in_page(kNext);
            const uint32_t page = User::page();
            const auto all = User::things();
            const auto s = std::ranges::find_if(all, [&](const auto& t) { return t.window == page && t.id == kSlider[trade]; });
            if (s != all.end()) user_.drag((s->area.left + s->area.right) / 2, (s->area.top + s->area.bottom) / 2, s->area.left + (s->area.right - s->area.left) * (2 * slot + 1) / 16, (s->area.top + s->area.bottom) / 2);
            user_.press_in_page(kTake);
            user_.answer(true);
        }
        done["hired"] += count() - before;
    }
    void automate() {                                           // recipes and the menu
        enum { kTab = 1025, kInvents = 1076, kChoosesMenu = 1077, kGroups = 1115 };
        if (!user_.go(View::PizzaView) || !user_.open_tab(kTab)) return;
        for (const int id : {int(kInvents), int(kChoosesMenu)}) {
            const uint16_t flag = id == kInvents ? Company::kInventsRecipes : Company::kChoosesMenu;
            if (!get([&] { return (own().automatic() & flag) != 0; })) user_.press_in_page(id);
        }
        const int before = get([] { return own().recipes().count; });
        user_.press_in_page(kGroups + user_.draw(0, 6));
        user_.answer(true);
        done["invented"] += get([] { return own().recipes().count; }) - before;
    }
    void create_recipe() {                                      // by hand
        enum { kTab = 1022, kPictures = 1289, kSave = 1287, kNew = 1288 };
        if (!user_.go(View::PizzaView) || !user_.open_tab(kTab)) return;
        const int before = get([] { return own().recipes().count; });
        user_.press_in_page(kNew);
        user_.answer(true);
        const uint32_t page = User::page();
        for (int kind = user_.draw(2, 5); kind > 0; --kind) {
            std::vector<User::Thing> shelf;
            for (const auto& t : User::things()) if (t.window == page && t.kind == gui::Kind::Button) shelf.push_back(t);
            if (shelf.empty()) break;
            user_.press(shelf[size_t(user_.draw(0, int(shelf.size()) - 1))]);
            user_.answer(true);
            for (int i = user_.draw(2, 8); i > 0; --i) user_.click(user_.draw(130, 430), user_.draw(130, 430), user_.chance(20) ? win32::Button::Right : win32::Button::Left);
        }
        user_.press_in_page(kSave);
        user_.answer(true);
        done["created recipe"] += get([] { return own().recipes().count; }) - before;
        put_on_menu();
    }
    void put_on_menu() {
        enum { kTab = 1024, kAdd = 1283 };
        if (!user_.go(View::PizzaView) || !user_.open_tab(kTab)) return;
        if (user_.press_in_page(kAdd)) user_.answer(true);
        ++done["changed menu"];
    }
    void advertise(int32_t restaurant) {
        enum { kTab = 1017, kMeans = 1082, kNextSlogan = 1092 };
        if (!user_.enter(own_number(), restaurant) || !user_.open_tab(kTab)) return;
        user_.press_in_page(kNextSlogan);
        user_.press_in_page(kMeans + user_.draw(0, 3));
        press_some(1);
        ++done["advertised"];
    }
    // Pages where the owner of large headquarters makes trouble for others.
    void make_trouble() {
        enum { kAnnoyances = 1023, kAttacks = 1024, kContest = 1022 };
        const auto rivals = get([] {
            std::vector<std::pair<int32_t, int32_t>> found;
            sim::Game& g = *running_game();
            for (int32_t i = 0; i < sim::kCompanies; ++i) if (Company* const c = g.company(i).get(); c && i != g.own_company()) for (int32_t r = 0; r < c->restaurants().count; ++r) found.emplace_back(i, r);
            return found;
        });
        if (rivals.empty()) return;
        const auto [company, restaurant] = rivals[size_t(user_.draw(0, int(rivals.size()) - 1))];
        if (!user_.enter(company, restaurant)) return;
        for (const int tab : {int(kAnnoyances), int(kAttacks), int(kContest)}) if (user_.open_tab(tab)) { press_some(6); ++done["made trouble"]; }
    }
    void recruit() {                                            // in the jail
        const auto jails = buildings([](Building& b) { return b.type() == BuildingType::Jail; });
        if (jails.empty() || !look_at_building(jails[0])) return;
        const int before = get([] { return own().staff().count; });
        press_some(5);
        done["recruited"] += std::max(0, get([] { return own().staff().count; }) - before);
    }
    void press_some(int n) {
        for (; n > 0; --n) {
            const uint32_t page = User::page();
            std::vector<User::Thing> all;
            for (const auto& t : User::things()) if (t.window == page && t.id != 8000) all.push_back(t);
            if (all.empty()) return;
            user_.press(all[size_t(user_.draw(0, int(all.size()) - 1))]);
            user_.answer(user_.chance(85));
        }
    }

    // One look after the business.
    void work() {
        const int have = restaurants();
        const double cash = money();
        if (level() == 0 && cash > 60'000 && !get([] { return bool(own().headquarters()); })) build(2);
        if (have == 0 || (have < 6 && cash > 40'000 && user_.chance(40))) rent();
        for (int32_t i = 0, n = restaurants(); i < n; ++i) {
            const auto [furniture, cooks, waiters, helpers, busy] = get([&] {
                Restaurant* const r = own().restaurants().at<Restaurant>(i);
                std::array<int, 5> all{};
                if (!r) return all;
                all[0] = r->furniture().count;
                for (int32_t s = 0; s < r->staff().count; ++s) switch (r->staff().at<sim::Shift>(s)->employee->profession()) {
                    case sim::Profession::Cook: ++all[1]; break;
                    case sim::Profession::Waiter: ++all[2]; break;
                    case sim::Profession::ErrandBoy: ++all[3]; break;
                    default: break;
                }
                all[4] = r->pending_change() || r->closed();
                return all;
            });
            if (busy) continue;
            if (furniture < 5) { if (user_.chance(50)) place_furniture(i, 4); furnish(i); continue; }
            if (cooks < 3) hire(i, int(sim::Profession::Cook), {0, 3, 5});
            if (waiters < 3) hire(i, int(sim::Profession::Waiter), {0, 3, 5});
            if (helpers < 3) hire(i, int(sim::Profession::ErrandBoy), {0, 3, 5});
            if (user_.chance(15)) advertise(i);
            if (user_.chance(5)) hire(i, int(sim::Profession::Manager), {3});
        }
        if (level() > 0) automate();
        if (user_.chance(30)) create_recipe();
        if (user_.chance(20)) build(user_.draw(0, 3));
        if (level() >= 2 && user_.chance(60)) make_trouble();
        if (level() >= 4 && user_.chance(50)) recruit();
        if (!user_.go(View::CityView)) throw Stuck("the city does not open");
    }
};

// ---- somebody who tries everything ---------------------------------------------------------------------------------------------------------
class Visitor {
    User& user_;
    using View = sim::Game::View;
    // What he keeps his hands off: it ends the game or the program.
    static bool ends_the_game(const User::Thing& t, int32_t view, uint32_t page) {
        enum { kLeaveOptions = 8017, kLeaveSaves = 8002, kLeaveCity = 8002, kAimsPage = 4 };
        if (t.window != page) return false;
        if (view == View::SystemView) return t.id == kLeaveOptions || t.id == kLeaveSaves;
        sim::Game* const g = running_game();
        return g && t.id == kLeaveCity && view < View::RestaurantView && g->page_number(view) == kAimsPage;
    }
    void change_place() {
        const auto random_entry = [&](auto list) { return MainThread::get([&] { sim::Game* const g = running_game(); if (!g || !g->cities().count) return static_cast<sim::Object*>(nullptr); /* loading */ auto& all = list(*g); return all.count ? all.template at<sim::Object>(int32_t(user_.dice() % uint32_t(all.count))) : nullptr; }); };
        switch (user_.draw(0, 11)) {
        case 0: case 1:
            if (auto* const b = random_entry([](sim::Game& g) -> sim::List& { return g.played_city().buildings(); })) user_.look_at(reinterpret_cast<Building&>(*b));
            break;
        case 2:
            if (auto* const p = random_entry([](sim::Game& g) -> sim::List& { return g.people(); })) user_.look_at(reinterpret_cast<Person&>(*p));
            break;
        case 3: case 4: case 5: {
            const auto [company, count] = MainThread::get([&] {
                sim::Game& g = *running_game();
                const int32_t c = int32_t(user_.dice() % uint32_t(sim::kCompanies));
                return std::pair(c, g.company(c) ? g.company(c)->restaurants().count : 0);
            });
            if (count) user_.enter(company, user_.draw(0, count - 1));
            break;
        }
        case 6: case 7: user_.go(View::PizzaView); break;
        case 8: user_.go(View::StatisticsView); break;
        case 9: if (user_.chance(40)) user_.go(View::SystemView); break;
        case 10: user_.go(View::CityView); break;
        default: {                                              // the headquarters, or the administration
            const bool own = user_.chance(50);
            const auto to = MainThread::get([&]() -> Building* {
                sim::Game& g = *running_game();
                if (own) return g.company(g.own_company())->headquarters().get();
                sim::List& all = g.played_city().buildings();
                for (int32_t i = 0; i < all.count; ++i) if (auto* const b = all.at<Building>(i); b->type() == BuildingType::Administration) return b;
                return nullptr;
            });
            if (!to || !user_.go(View::CityView)) break;
            MainThread::run([&] {
                sim::Game& g = *running_game();
                g.shown_building() = to;
                guest::thiscall(0x4850a0, sim::address_of(&g), {uint32_t(own ? View::HeadquartersView : View::OfficeView), 1});
            });
            User::wait([] { sim::Game* const g = running_game(); return !g || !g->next_view(); }, 200);
        }
        }
    }
public:
    std::set<std::pair<int32_t, int32_t>> pages;                // view and page that he saw
    explicit Visitor(User& u) : user_(u) {}
    void stroll(int presses) {
        for (int i = 0; i < presses; ++i) {
            if (i == 0 || user_.chance(12)) change_place();
            const auto [view, number] = MainThread::get([] { sim::Game* const g = running_game(); return g ? std::pair(g->view(), g->view() < kResults ? g->page_number(g->view()) : 0) : std::pair(0, 0); });
            if (view == 0 || view >= kResults) return;
            pages.emplace(view, number == sim::kAll ? 0 : number == 10 && view < View::PizzaView ? 100 + MainThread::get([] { sim::Game* const g = running_game(); return g ? g->subject() : 0; }) : number);
            const uint32_t page = User::page(), dialog = User::dialog(), tabs = User::tabs();
            std::vector<User::Thing> in_page, elsewhere, in_dialog;
            for (const auto& t : User::things()) {
                if (ends_the_game(t, view, page)) continue;
                (dialog && t.window == dialog ? in_dialog : t.window == page ? in_page : elsewhere).push_back(t);
            }
            if (!in_dialog.empty() && user_.chance(80)) { user_.chance(70) ? user_.answer(user_.chance(75)) : user_.press(in_dialog[size_t(user_.draw(0, int(in_dialog.size()) - 1))]); continue; }
            const int what = user_.draw(1, 100);
            if (what <= 6) user_.click(user_.draw(10, 570), user_.draw(40, 540), user_.chance(25) ? win32::Button::Right : win32::Button::Left);
            else if (what <= 8) user_.drag(user_.draw(100, 500), user_.draw(100, 500), user_.draw(100, 500), user_.draw(100, 500), win32::Button::Right);
            else if (what <= 10) user_.key(std::array{"F1", "F2", "F3", "F4", "Left", "Right", "Space"}[size_t(user_.draw(0, 6))]);
            else if (what <= 30 && !elsewhere.empty()) {
                const auto& t = elsewhere[size_t(user_.draw(0, int(elsewhere.size()) - 1))];
                if (view != View::SystemView || t.window != tabs || t.id != 1009 || user_.chance(5)) user_.press(t);     // loading takes the days back
            } else if (!in_page.empty()) user_.press(in_page[size_t(user_.draw(0, int(in_page.size()) - 1))]);
        }
        if (User::view() && User::view() < kResults) user_.go(View::CityView);
    }
};

// Where every thread is at the moment: after a crash, or when nothing goes on. Needs gdb.
void show_threads() {
    if (sim::Game* const g = running_game()) {
        std::fprintf(stderr, "view %d, next %d, page %d, paused %d, map %x, room %d, height %d of %d, drag %d, hours %d\n", g->view(), g->next_view(), g->view() < kResults ? g->page_number(g->view()) : 0, g->paused(),
                     sim::address_of(g->shown_map().get()), g->shows_room(), g->view_height(), ref<int32_t>(0x580a50), int(g->drag()), g->clock_object() ? g->clock().total_hours : -1);
        if (sim::Map* const m = g->shown_map().get()) std::fprintf(stderr, "map: view %d %d, wanted %d %d, limits %d %d %d %d, columns %d\n", m->view_x(), m->view_y(), m->wanted_view_x(), m->wanted_view_y(), m->view_min_x(), m->view_min_y(), m->view_max_x(), m->view_max_y(), m->columns());
    }
    const std::string command = std::format("gdb -p {} -batch -ex 'set print frame-arguments scalars' -ex 'thread apply all backtrace -full 24' 2>&1 >&2 | grep -v 'debug info' >&2", getpid());
    if (std::system(command.c_str())) std::fprintf(stderr, "no debugger\n");
}

// ---- a run ------------------------------------------------------------------------------------------------------------------------------------
class Run {
    const Options& options_;
    Game& game_;
    User user_;
    Owner owner_{user_};
    Visitor visitor_{user_};
    std::ofstream file_;
    std::ostream& out_;
    std::mutex lines_mutex_;
    std::vector<std::string> lines_;                            // of the thread of the windows, until they are written
    std::atomic<int64_t> hours_{0};                             // that ended since the start of the run
    int32_t last_hour_ = -1, last_day_ = -1;
    double begun_ = real_seconds();
    int games_ = 0, reloads_ = 0, days_ = 0;

    void write_lines() {
        std::lock_guard l(lines_mutex_);
        for (const std::string& s : lines_) out_ << s << '\n';
        if (!lines_.empty()) out_.flush();
        lines_.clear();
    }
    void event(std::string_view what, std::string_view more = "") {
        std::lock_guard l(lines_mutex_);
        lines_.push_back(Json().put("event", what).put("text", more).put("time", real_seconds() - begun_).take());
    }
    // On the thread of the windows, before every picture.
    void watch() {
        sim::Game* const g = running_game();
        if (!g || !g->clock_object() || !g->company(0) || g->view() >= kResults) { last_hour_ = -1; return; }
        const int32_t hour = g->clock().total_hours, day = g->clock().days;
        if (last_hour_ < 0 || hour < last_hour_) { last_hour_ = hour; last_day_ = day; }         // a new one, or one that was loaded
        if (hour == last_hour_ || g->paused()) return;
        hours_ += hour - last_hour_;
        last_hour_ = hour;
        if (options_.money) if (Company& own = *g->company(g->own_company()); own.money() < options_.money) own.money() = options_.money;
        if (day == last_day_ || g->clock().hour != 0) return;
        last_day_ = day;
        ++days_;
        const std::string line = describe_day(*g);
        std::lock_guard l(lines_mutex_);
        lines_.push_back(line);
    }
    // On the thread of the windows.
    static bool over_now() { sim::Game* const g = running_game(); return !g || g->view() >= kResults || !g->company(0) || !g->goes_on(); }
    static bool runs_now() { return !over_now() && !running_game()->next_view(); }
    // On the thread of the user.
    static bool is_over() { return MainThread::get(over_now); }
    static bool runs() { return MainThread::get(runs_now); }
    // A view that is just being changed is not the end: the change waits for the other threads, which can take longer than a step here.
    static bool goes_on() { return User::wait([] { return runs_now() || over_now(); }, 5000) && !is_over(); }

    void fast(bool on) {
        game::set_redraw_period(on ? 1000 : 16);                // pictures cost most of the time and change nothing
        if (options_.speed > 0) game::set_speed(on ? options_.speed : 1);
        else game::let_time_jump(on);
    }
    // Lets the game's hours pass. False: the game is over.
    bool play(int64_t hours) {
        const int64_t end = hours_ + hours;
        int64_t seen = hours_;
        auto since = live::clock::now();
        MainThread::run([] { if (sim::Game* const g = running_game(); g && g->paused() && !g->dialog()) guest::thiscall(resume_function(), sim::address_of(g)); });
        fast(true);
        while (hours_ < end) {
            game_.pause(2);
            if (guest::has_exited()) throw GameEnded("the program ended");
            if (seen != hours_) { seen = hours_; since = live::clock::now(); }
            const double waits = std::chrono::duration<double>(live::clock::now() - since).count();
            if (waits > 0.5) {                                  // does something want an answer?
                if (is_over()) break;
                if (!runs()) continue;
                user_.answer(user_.chance(50));
                MainThread::run([] { if (sim::Game* const g = running_game(); g && g->paused() && !g->dialog()) guest::thiscall(resume_function(), sim::address_of(g)); });
            }
            if (waits > (!options_.llm.empty() ? 400 : options_.speed > 0 ? 60 : 30)) throw Stuck("the clock stands still");
        }
        fast(false);
        return goes_on();
    }
    static uint32_t resume_function() { return 0x488d20; }

    fs::path saved() const { return game_.save_dir / "Save" / "Games" / "save_999.piz"; }
    void save() {
        std::error_code ec;
        fs::remove(saved(), ec);
        user_.go(sim::Game::CityView);
        game::request_quick_save();
        if (!game_.wait([&] { return fs::exists(saved()); }, 20'000)) throw Stuck("the game was not saved");
        MainThread::passes(1);
        std::string why;
        if (!game::check_save(saved(), why)) throw Stuck("the saved game is damaged: " + why);
    }
    void load(const fs::path& file) {
        fs::create_directories(saved().parent_path());
        if (file != saved()) {
            fs::copy_file(file, saved(), fs::copy_options::overwrite_existing);
            std::error_code none;                               // what language models remember, when there is something
            fs::copy_file(file.string() + ".minds", saved().string() + ".minds", fs::copy_options::overwrite_existing, none);
        }
        user_.go(sim::Game::CityView);
        const auto year = [] () -> uint16_t& { return running_game()->clock().year; };
        constexpr uint16_t kNoYear = 60'000;                    // only the loaded game has another one
        MainThread::run([&] { year() = kNoYear; last_hour_ = -1; });
        game::request_quick_load();
        if (!User::wait([&] { sim::Game* const g = running_game(); return g && year() != kNoYear && g->view() == sim::Game::CityView && !g->next_view(); }, 5000)) throw Stuck("the game was not loaded");
        ++reloads_;
    }

    void start() {
        if (!game_.to_menu()) throw Stuck("the main menu does not come");
        MainThread::run([&] {
            sim::GameSettings& s = settings_of_game();
            sim::CompanyChoice& own = s.companies[0];
            std::strcpy(own.player_name, "Tester");
            std::strcpy(own.company_name, "Long Play");
            own.money = 100;
            own.takes_part = 1;
            s.difficulty = options_.difficulty;
            s.population = options_.population;
            s.has_missions = uint8_t(options_.has_missions);
            s.play_time = 11;                                   // for ever
            for (int32_t& g : s.goals) g = -1;
            if (options_.mission >= 0) {
                s.free_game = 0;
                s.mission = options_.mission;
                std::strcpy(s.city, campaign_cities().at<char>(options_.mission));
                s.city[3] = 0;
            } else {
                s.free_game = 1;
                s.mission = 0;
                std::strcpy(s.city, options_.city.c_str());
                s.start_headquarters = options_.headquarters;
                s.has_start_headquarters = options_.headquarters > 0;
                s.most_headquarters = 6;
                s.has_most_headquarters = 1;
                for (int i = 1; i < sim::GameSettings::kCompanies; ++i) s.companies[i].takes_part = i <= options_.rivals;
            }
            next_menu_page() = sim::MenuPage::Play;
        });
        if (!User::wait([] { sim::Game* const g = running_game(); return g && g->view() == sim::Game::CityView && g->main_window() && !g->next_view() && !g->paused(); }, 5000)) throw Stuck("the game does not begin");
        ++games_;
        MainThread::run([&] {
            sim::Game& g = *running_game();
            const std::string text = std::format("{} with {} companies, headquarters {}", g.played_city().short_name(), g.company_count(), g.played_city().headquarters_level()[0]);
            event("begins", text);
        });
    }
    // From the results to whatever comes: the next mission, the same once more, or the main menu.
    void leave_results() {
        enum { kSecondOfPoints = 1444, kSecondOfCurves = 1432, kStart = 1076 };
        for (int i = 0; i < 40; ++i) {
            for (constexpr uint32_t kFilmWindow = 0x57df90; ref<volatile uint32_t>(kFilmWindow); game_.pause(200)) game_.key("Escape");  // the end of the campaign
            const auto [is_there, view] = MainThread::get([] { sim::Game* const g = running_game(); return std::pair(g != nullptr, g ? g->view() : 0); });
            if (!is_there || view < kResults) { event("left results"); return; }
            const bool pressed = view == kPoints || view == kResults ? user_.press(kSecondOfPoints) : view == kCurves ? user_.press(kSecondOfCurves) : view == kBriefing ? user_.press(kStart) : false;
            if (!pressed) if (const auto all = User::things(); !all.empty()) user_.press(all[size_t(user_.draw(0, int(all.size()) - 1))]);
            MainThread::passes(3);
        }
        throw Stuck("the results do not end");
    }
    // By the game's own way: the goal, the clock or the debts are set, the rest happens by itself.
    void finish() {
        enum { kAimsTab = 1025, kLeaveCity = 8002 };
        if (options_.end == "none") return;
        if (options_.end == "win") {
            MainThread::run([] { guest::thiscall(0x4f5fd0, sim::address_of(running_game()->player(0)->tasks().get()), {1, 1}); });
            event("won");
            play(1);
            user_.go(sim::Game::CityView);
            user_.open_tab(kAimsTab);
            if (!user_.press_in_page(kLeaveCity)) throw Stuck("the city cannot be left");
            user_.answer(true);
        } else {
            MainThread::run([&] {
                sim::Game& g = *running_game();
                if (options_.end == "lose") g.player(0)->tasks()->hours_left() = 1;
                else if (options_.end == "bankrupt") g.company(g.own_company())->money() = -50'000'000;
            });
            event(options_.end);
            if (options_.end != "quit") for (int i = 0; i < 400 && play(1); ++i) {}
        }
        if (options_.end == "quit") return;
        if (!User::wait([] { sim::Game* const g = running_game(); return !g || g->view() >= kResults; }, 500)) throw Stuck("no results come");
        event("results", std::format("view {}", User::view()));
    }
    void hire_mind() {
        Settings s;
        s.llm = true; s.llm_context = std::max(options_.context, 0); s.llm_partner = options_.llm == "claude" || options_.llm == "codex" ? options_.llm : "server"; s.llm_address = options_.llm;
        s.llm_model = s.llm_claude_model = s.llm_codex_model = options_.model; s.llm_thinking = options_.thinking; s.llm_players = options_.players; s.llm_requests_a_day = options_.requests_a_day; s.llm_pause = 0;
        Paths paths;
        paths.state = fs::absolute(options_.out.string() + ".state");
        paths.data = paths.state;
        llm::Config c = llm::config_from(s, paths);
        c.log = options_.out.string() + ".llm";
        c.once = options_.context < 0;
        static Patient* const mind = new Patient(std::move(c), [this](const std::string& who, const std::string& text) { event("remark", who + ": " + text); });
        mind->waits = options_.patient != 0;
        mind->patience = std::chrono::seconds(60);
        mind->on_result = [this](int32_t player, const sim::MoveResult& r) {
            std::lock_guard l(lines_mutex_);
            lines_.push_back(Json().put("event", "move").put("player", player).put("day", running_game()->clock().days).put("hour", running_game()->clock().hour).put("kind", int(r.move.kind)).put("result", int(r.kind)).put("text", r.reason).take());
        };
        sim::set_rival_mind(mind);
    }
    void visit() {
        if (options_.user == "owner" || options_.user == "both") owner_.work();
        if (options_.user == "visitor" || options_.user == "both") visitor_.stroll(options_.presses);
    }
    void play_days() {
        const int64_t hours = int64_t(options_.days) * 24;
        const int step = options_.user == "none" && !options_.reload ? 24 : options_.every;
        int64_t since_load = 0;
        for (int64_t done = 0; done < hours; done += step) {
            if (!goes_on()) break;
            if (options_.user != "none") visit();
            if (!goes_on() || !play(step)) break;
            write_lines();
            if (options_.reload && (since_load += step) >= options_.reload) {
                since_load = 0;
                save();
                load(saved());
            }
        }
    }
public:
    Run(const Options& o, Game& g) : options_(o), game_(g), user_(o.seed), out_(o.out.empty() ? std::cout : file_) { if (!o.out.empty()) file_.open(o.out, std::ios::app); }
    int go() {
        int result = 0;
        std::string end = "done";
        try {
            MainThread::each_pass = [this] { watch(); };
            if (!options_.llm.empty()) hire_mind();
            MainThread::install();
            start();
            event("first picture");
            if (!options_.load.empty()) { load(options_.load); event("loaded"); }
            for (int i = 0; i < options_.missions; ++i) {
                const int before = days_;
                play_days();
                if (!goes_on()) event("over early", std::format("view {} after {} of {} days", User::view(), days_ - before, options_.days));
                else finish();
                if (User::view() >= kResults) leave_results();
                if (i + 1 == options_.missions) break;
                if (!User::wait([] { sim::Game* const g = running_game(); return g && g->view() == sim::Game::CityView && g->main_window() && !g->paused(); }, 5000)) { event("no other mission"); break; }
                ++games_;
                event("next mission", MainThread::get([] { return std::string(running_game()->played_city().short_name()); }));
            }
            if (!options_.save_to.empty() && goes_on()) { save(); fs::copy_file(saved(), options_.save_to, fs::copy_options::overwrite_existing); }
        } catch (const std::exception& e) {
            end = e.what();
            if (guest::crashed()) end += ", crashed";
            show_threads();
            result = 1;
        }
        if (const std::string missing = guest::missing_function(); !missing.empty()) { end = missing; result = 1; }
        write_lines();
        fast(false);
        Json j;
        j.put("event", "end").put("text", end).put("result", result).put("days", days_).put("hours", double(hours_)).put("games", games_).put("reloads", reloads_).put("presses", double(user_.presses));
        j.put("refused", double(user_.refused)).put("boxes", int(game_.host.boxes)).put("pages", double(visitor_.pages.size())).put("memory", memory_mb()).put("cpu", cpu_seconds()).put("time", real_seconds() - begun_);
        j.open("done", '{');
        for (const auto& [what, count] : owner_.done) j.put(what, count);
        j.close('}').open("seen", '[');
        for (const auto& [view, page] : visitor_.pages) j.put("", std::format("{}.{}", view, page));
        out_ << j.close(']').take() << std::endl;
        if (result) return result;
        win32::post_close();
        uint32_t code = 1;
        if (!game_.wait([] { return guest::has_exited(); }, 20'000)) { std::fprintf(stderr, "the program does not end\n"); return 1; }
        guest::has_exited(&code);
        return int(code);
    }
};
} // namespace

int main(int argc, char** argv) {
    Options o;
    if (!read_options(argc, argv, o)) { std::fprintf(stderr, "usage: long_play GAME_DIR [--name value ...], see the options at the top of long_play.cpp\n"); return 2; }
    if (o.game_dir.empty() || !fs::exists(o.game_dir)) { std::fprintf(stderr, "SKIPPED: no game\n"); return 77; }
    prctl(PR_SET_PTRACER, PR_SET_PTRACER_ANY);                  // long_play.py asks a debugger where a program hangs
    log::set_level(std::getenv("PC2_LOG") ? std::getenv("PC2_LOG") : "warn");
    const bool own_directory = o.work.empty();
    if (own_directory) o.work = fs::temp_directory_path() / ("pc2-long-play-" + std::to_string(getpid()));
    fs::create_directories(o.work);
    static Game game;                                           // threads of the game run until the process ends
    if (o.code != "alone") game.start_game = [native = o.code == "native"](const auto& options, auto& host, auto& e) { return original_program::start_game(options, native, host, e); };
    game.settings.autosave_minutes = o.autosave;
    int result = 1;
    if (!game.start(o.game_dir, o.work)) std::fprintf(stderr, "%s\n", game.error.c_str());
    else {
        if (o.code == "alone") {                                // where a thread looks again and again whether another one is ready, time cannot jump
            static guest::addr sleep;
            sleep = std::exchange(ref<guest::addr>(0x55c08c), guest::stdcall_thunk<+[](uint32_t ms) { guest::call(sleep, {game::time_jumps() ? std::min(ms, 1u) : ms}); }>("Sleep"));
        }
        static Run run(o, game);
        result = run.go();
    }
    std::error_code ec;
    if (own_directory) fs::remove_all(o.work, ec);
    std::fflush(nullptr);
    _exit(result);
}
