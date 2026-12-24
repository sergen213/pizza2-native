#include "port/rivals.h"
#include <cstring>
#include "port/port.h"
#include "runtime/internal.h"
#include "sim/advertising.h"
#include "sim/building.h"
#include "sim/company.h"
#include "sim/furnishing.h"
#include "sim/game.h"
#include "sim/recipe.h"
#include "sim/rival_ports.h"
#include "sim/rivals.h"
#include "sim/warehouse.h"

namespace pc2::port {
using namespace guest;
namespace {
using namespace sim;
constexpr addr kGame = 0x57c670, kSettings = 0x57bb20, kSound = 0x57ba0c, kStartCash = 0x57bcd8, kStartCashStride = 0xc0;
constexpr addr kSleep = 0x55c08c, kWait = 0x55c090, kTime = 0x55c294, kQuitEvent = 0x57c0d8;   // imports, and an event
constexpr addr kCityMap = 0x25c, kOtherWindow = 0x264;  // of the game: open windows
constexpr uint32_t kNone = uint32_t(-1);

template <class T> uint32_t word(T v) {
    if constexpr (std::is_pointer_v<T>) return to_guest(v);
    else return uint32_t(v);
}
template <class... A> uint32_t on(addr fn, const void* self, A... args) { return thiscall(fn, to_guest(self), {word(args)...}); }
template <class... A> int32_t whole(addr fn, const void* self, A... args) { return int32_t(on(fn, self, args...)); }
template <class... A> double number(addr fn, const void* self, A... args) { on(fn, self, args...); return take_float(); }
template <class T, class... A> T* object(addr fn, const void* self, A... args) { return ptr<T>(on(fn, self, args...)); }
bool low(uint32_t eax) { return uint8_t(eax); }     // the original's bool

struct Ports final : RivalPorts {
    // The addresses of the texts are where the program keeps pointers to them.
    template <class... A> uint32_t message(int32_t kind, int32_t a, int32_t b, int32_t c, const Building* where, addr title, addr text, A... args) {
        return call(0x48bf90, {word(&game()), word(kind), word(a), word(b), word(c), word(where), ref<addr>(title), ref<addr>(text), word(args)...});
    }
    void notify(addr window, int32_t what, uint32_t argument) {
        if (const addr w = game().field<addr>(window)) thiscall(0x5301c0, w, {uint32_t(what), 0x23, argument});
    }

    const GameSettings& settings() override { return ref<const GameSettings>(kSettings); }
    int32_t start_cash_percent(int32_t company) override { return ref<int32_t>(kStartCash + uint32_t(company) * kStartCashStride); }
    uint32_t now_ms() override { return call(ref<addr>(kTime)); }
    void sleep(uint32_t ms) override { call(ref<addr>(kSleep), {ms}); }
    bool program_ends() override { return call(ref<addr>(kWait), {ref<addr>(kQuitEvent), 0}) == 0; }
    void lock_game() override { on(0x486be0, &game(), 0); }
    void unlock_game() override { on(0x486e00, &game()); }

    void hint_warehouse() override {
        constexpr uint32_t kThisHint = 6;
        if (on(0x48c000, &game(), kThisHint)) return;
        on(0x48c040, &game(), message(-1, 5, 1, 0xb, nullptr, 0x582d88, 0x582c4c), kThisHint);
    }
    void cannot_furnish(Restaurant& r) override { message(0x29, 5, 4, 7, r.building().get(), 0x5828c0, 0x582ea0, r.name()); }
    void company_lost(Company& c, bool own) override {
        if (own) message(0x2b, 5, -1, -1, nullptr, 0x582dcc, 0x581fcc, c.name());
        else message(0x31, 3, -1, -1, nullptr, 0x582dcc, 0x581fcc, c.name());
    }
    void protection_news(News news, Company& other) override {
        const addr text = news == News::ProtectionStarts ? 0x581ab8 : news == News::ProtectionEnds ? 0x5816b4 : 0x581d3c;
        message(-1, 4, -1, -1, nullptr, news == News::ProtectionStarts ? 0x582984 : 0x580f04, text, other.name());
    }
    void protection_demanded(Company& by, int32_t price) override { message(-1, 4, -1, -1, nullptr, 0x5825a8, 0x5817bc, by.name(), price); }
    void employee_killed(Restaurant& r, Person& p) override {
        message(-1, 4, 4, 2, r.building().get(), 0x5828a8, 0x58190c, &p.field<char>(4), r.name());
    }
    void buildings_changed(bool city_map) override { notify(city_map ? kCityMap : kOtherWindow, int32_t(0xfffe7977), 1); }
    bool city_map_is_open() override { return game().field<addr>(kCityMap); }
    void guards_changed() override { notify(kOtherWindow, int32_t(0xfffe79f0), 0); }
    void shown_building_changed() override { notify(kCityMap, int32_t(0xfffe7972), 1); }
    void choose_music() override { thiscall(0x547e70, ref<addr>(kSound)); }
    void sound_alarm() override { thiscall(0x548d70, ref<addr>(kSound)); }
    void count_for_campaign(int32_t goal) override { on(0x4f5fa0, game().players()[0]->campaign().get(), goal); }
    void set_campaign_progress(int32_t goal, int32_t value) override { on(0x4f5f70, game().players()[0]->campaign().get(), goal, value); }

    int32_t level(Company& c) override { return whole(0x4e2280, &c); }
    bool pay(Company& c, CompanyExpense e, float amount, bool only) override { return low(on(0x4e0b60, &c, e, bits(amount), only, kNone)); }
    double profit_of_last_year(Company& c) override { return number(0x4e3780, &c); }
    int32_t add_restaurant(Company& c, Restaurant& r) override { return whole(0x4ddb80, &c, &r); }
    void go_bankrupt(Company& c) override { on(0x4e3900, &c, 0); }
    void hire(Company& c, Person& p, Role role) override { on(0x4e2080, &c, p.id(), role); }
    void dismiss(Company& c, int32_t person) override { on(0x4e2110, &c, person); }
    int32_t available(Company& c, Role role) override { return whole(0x4e1d40, &c, role); }
    int32_t idle(Company& c, Role role) override { return whole(0x4e1ee0, &c, role); }
    Hireling* find_idle(Company& c, Role role) override { return object<Hireling>(0x4e1e40, &c, role); }
    Hireling* weakest_idle(Company& c, Role role) override { return object<Hireling>(0x4e1fe0, &c, role); }
    int32_t most_staff(Company& c, Role role) override { return whole(0x4e3730, &c, role); }
    int32_t guards_of(Company& c, Restaurant& r) override { return whole(0x4e2750, &c, &r, Role::Guard); }
    Hireling* guard_of(Company& c, Restaurant& r, bool inside) override { return object<Hireling>(0x4e2860, &c, &r, inside); }
    void buy_guard_training(Company& c) override { on(0x4e3660, &c); }
    int32_t thug_training_price(Company& c) override { return whole(0x4e3820, &c); }
    int32_t gangster_training_price(Company& c) override { return whole(0x4e3890, &c); }
    void train_thugs(Company& c) override { on(0x4e2950, &c); }
    void train_gangsters(Company& c) override { on(0x4e28e0, &c); }
    void demand_protection(Company& c, Restaurant& r, int32_t price, Hireling& h) override { on(0x4e3d30, &c, &r, price, &h); }
    void start_protection(Company& c, int32_t payer) override { on(0x4e3dd0, &c, payer); }
    void end_protection(Company& c, int32_t payer, int32_t ended_by) override { on(0x4e3d80, &c, payer, ended_by, 1); }
    void supply_from(Company& c, Restaurant& r, Warehouse& w) override { on(0x4e22c0, &c, &r, &w); }
    double ingredient_price(Company& c, City& city, Supplier& s) override { return number(0x4e2410, &c, &city, &s); }

    int32_t recipes_on_menu(Company& c) override { return whole(0x4ddde0, &c); }
    Recipe* recipe_on_menu(Company& c, int32_t position) override { return object<Recipe>(0x4dde30, &c, position); }
    int32_t rarest_group(Company& c, int32_t limit) override { return whole(0x4e0e90, &c, limit); }
    Recipe* best_unused_for(Company& c, int32_t group) override { return object<Recipe>(0x4e3e80, &c, group); }
    void put_on_menu(Company& c, Recipe& r, bool on_it) override { on(0x4e3460, &c, &r, on_it); }
    bool uses(Company& c, Recipe& r) override { return low(on(0x4e0f10, &c, &r)); }
    void remove_recipe(Company& c, Recipe& r) override { on(0x4ddd60, &c, &r); }
    void forget_sales(Company& c) override { on(0x4e1b80, &c); }
    List* slow_sellers(Company& c) override { return object<List>(0x4e1bc0, &c); }
    void invent(Recipe* r, int32_t company, int32_t group, int32_t city) override { on(0x510c90, r, company, group, 2, city, kNone); }
    void name_after_ingredient(Recipe& r, int32_t company) override { on(0x513a90, &r, company); }
    double profit_of(Recipe& r, int32_t quarter) override { return number(0x5100b0, &r, quarter, 0, kNone); }
    void create(Advertising* a, int32_t kind) override { on(0x50f630, a); on(0x50fb40, a, kind); }
    void stop(Company& c, Advertising& a) override { on(0x4e3ab0, &c, &a, 0); }
    void set_running(Advertising& a, bool running, int32_t company) override { on(0x50fb70, &a, running, company); }
    int32_t effect(Advertising& a, int32_t company) override { return whole(0x50f840, &a, company); }
    Advertising* poster_on(Company& c, Building& b) override { return object<Advertising>(0x4e3510, &c, &b); }
    void show_poster(City& city, Building& b, Company& c) override { on(0x4dc540, &city, 1, &b, &c); }

    void create(Restaurant* r, int32_t size, int32_t company, int32_t city) override { on(0x476b60, r, size, company, city); }
    void invent_name(Restaurant& r) override { on(0x477aa0, &r); }
    void move_into(Restaurant& r, Building& b) override { on(0x47c2b0, &r, &b); }
    void check_all(Restaurant& r) override { on(0x47fb70, &r); }
    void check_equipment(Restaurant& r) override { on(0x47f100, &r); }
    void check_staff(Restaurant& r) override { on(0x47ec70, &r); }
    void staff_changed(Restaurant& r) override { on(0x4805d0, &r); }
    void update_speeds(Restaurant& r) override { on(0x480690, &r); }
    bool spend(Restaurant& r, RestaurantExpense e, float amount, bool only) override { return low(on(0x477e40, &r, e, bits(amount), only, kNone)); }
    double income(Restaurant& r, int32_t quarter) override { return number(0x477fe0, &r, kNone, kNone, quarter); }
    double expenses(Restaurant& r, int32_t quarter) override { return number(0x478090, &r, kNone, kNone, quarter); }
    void request_change(Restaurant& r, Restaurant::Change change) override { on(0x47f420, &r, change); }
    void forget_reports(Restaurant& r) override { on(0x47c590, &r); }
    void set_own_pizza(Restaurant& r, Recipe& recipe) override { on(0x477bd0, &r, &recipe); }
    void repair_all(Restaurant& r, int32_t below) override { const StackMemory costs(4); on(0x47f2e0, &r, 1, below, costs.at()); }
    bool expel_killers(Restaurant& r) override { return on(0x47f670, &r); }
    int32_t rating(Restaurant& r, int32_t group) override { return whole(0x47a3b0, &r, group, 0); }
    int32_t cleanliness(Restaurant& r) override { return whole(0x4781b0, &r); }
    int32_t count_vermin(Restaurant& r) override { return whole(0x47fed0, &r); }
    int32_t count_guards(Restaurant& r) override { return whole(0x480060, &r); }
    int32_t count_staff(Restaurant& r, int32_t profession) override { return whole(0x47aac0, &r, profession); }
    int32_t count_ovens(Restaurant& r) override { return whole(0x47cc10, &r, FurnitureType::Oven); }
    void hire(Restaurant& r, Shift& s, int32_t profession) override { on(0x47c3e0, &r, &s, profession, 0); }
    void dismiss(Restaurant& r, Shift& s) override { on(0x47a9d0, &r, &s, 0); }
    void rate_room(Restaurant& r) override { on(0x478db0, &r); }
    int32_t count_nearby(Restaurant& r) override { return whole(0x481140, &r); }
    bool can_change_now(Restaurant& r) override { return on(0x47fa40, &r); }
    void change_now(Restaurant& r) override { on(0x486f30, &game(), &r); }
    void clear_room(Restaurant& r) override { on(0x47c5e0, &r, 0); }
    void finish_furnishing(Restaurant& r) override { on(0x47c7d0, &r); }
    void remove_all_litter(Restaurant& r) override { on(0x47c730, &r); }
    void cover_floor(Restaurant& r, int32_t style, int32_t wallpaper) override { on(0x47e5e0, &r, style, wallpaper); }
    void cover_walls(Restaurant& r, int32_t style) override { on(0x47e6a0, &r, style); }
    int32_t heaters_needed(Restaurant& r) override { return whole(0x47c830, &r); }

    Cell* cell(Map& m, int32_t column, int32_t row) override { return object<Cell>(0x4ef4b0, &m, column, row); }
    void put_sprite(Map& m, Cell& c, int32_t sprite, int32_t layer) override { on(0x4ed330, &m, &c, sprite, layer); }
    void build_footpaths(Map& m, Restaurant& r) override { on(0x4f3200, &m, &r); }
    bool is_floor(int32_t sprite) override { return call(0x4f29d0, {word(sprite)}); }
    bool is_kitchen(int32_t sprite) override { return low(call(0x4f2a60, {word(sprite)})); }
    bool is_stock(int32_t sprite) override { return call(0x4f2a80, {word(sprite)}); }
    bool is_for_guests(int32_t sprite) override { return call(0x4f2aa0, {word(sprite)}); }
    FurnitureType* furniture_of(int32_t sprite) override { return ptr<FurnitureType>(call(0x4e4140, {word(sprite)})); }
    double furniture_price(FurnitureType& t, Player& buyer) override { return number(0x4e4060, &t, &buyer); }
    Furniture* create_furniture(void* memory, int32_t type, int32_t variant) override { return object<Furniture>(0x4e5d60, memory, type, variant); }

    Warehouse* create_warehouse(void* memory) override { return object<Warehouse>(0x513c90, memory, 0); }
    void destroy_warehouse(Warehouse& w) override { on(0x4871a0, &game(), &w); }
    void pay_rent(Warehouse& w) override { on(0x5140e0, &w); }
    void choose_supplier(Warehouse& w, int32_t supplier) override { on(0x514450, &w, supplier); }
    int32_t fill_level(Warehouse& w) override { return whole(0x5144f0, &w); }
    void name_after_city(Warehouse& w, City& c) override { call(0x54dd83, {word(&w.field<char>(4)), 0x568964, word(&c.field<char>(4)), word(c.warehouses_built())}); }

    Quote quote(City& c, Building& b, Work work, int32_t company) override {
        const StackMemory m(12);
        std::memset(ptr(m.at()), 0, 12);
        on(0x4d5dd0, &c, &b, work, m.at(0), m.at(4), company, m.at(8));
        return ref<Quote>(m.at());
    }
    int32_t extension_cost(City& c, Work work, int32_t level) override { return whole(0x4d6390, &c, work, level); }
    void start_work(City& c, Building& b, Work work, int32_t company, int32_t type, int32_t sprite) override { on(0x4d77b0, &c, &b, work, company, type, sprite); }
    List* buildings_of(City& c, int32_t type, bool for_sale) override { return object<List>(0x4d59c0, &c, type, 0, for_sale); }
    List* empty_restaurants(City& c) override { return object<List>(0x4d5b90, &c); }
    int32_t count(City& c, int32_t type) override { return whole(0x4d8780, &c, type); }
    int32_t position_of(City& c, Building& b) override { return whole(0x4d7e90, &c, &b); }
    int32_t guests_near(City& c, Building& b, int32_t radius) override { return whole(0x4d8320, &c, &b, radius); }
    void guests_by_day(City& c, Building& b, int32_t (&counts)[kGuestTypes][kSlots]) override {
        const StackMemory m(sizeof counts);
        on(0x4d7d60, &c, &b, m.at());
        std::memcpy(counts, ptr(m.at()), sizeof counts);
    }
    int32_t x_of(Building& b) override { return whole(0x4d2320, &b); }
    int32_t y_of(Building& b) override { return whole(0x4d2360, &b); }
    bool is_empty_restaurant(Building& b) override { return low(on(0x4d2e40, &b)); }
    int32_t radius(Building& b) override { return b.influence() ? whole(0x4e4490, b.influence().get()) : -1; }
    void set_owner(City& c, Building& b, int32_t company) override { on(0x4dc720, &c, &b, company); }
    void map_changed(City& c) override { c.map().get()->field<int32_t>(0xf4) = 1; }
    int32_t best_sponsor(City& c) override { return whole(0x4d8090, &c); }
    void donate_to_mayor(City& c, int32_t company, uint32_t amount) override { on(0x4da200, &c, company, amount); }
    Supplier& supplier(City& c, int32_t i) override { return c.field<Supplier>(0xdc8 + size_t(i) * 0x60); }
    void send_exterminators(City& c, int32_t kind, Restaurant& r) override { on(0x4d5250, &c, kind, &r); }

    int32_t count_applicants(City& c) override { return whole(0x4d6ba0, &c, kNone); }
    Applicant* applicant(City& c, int32_t position_or_id, int32_t* other) override {
        const StackMemory m(4);
        Applicant* const a = object<Applicant>(0x4d8120, &c, position_or_id, other ? m.at() : 0);
        if (other) *other = ref<int32_t>(m.at());
        return a;
    }
    Applicant* new_applicant(City& c, int32_t profession) override { return object<Applicant>(0x4d4940, &c, profession); }
    bool remove_applicant(City& c, Applicant& a) override { return on(0x4d6c00, &c, &a); }
    Person& person_of(Employee& e) override { return *object<Person>(0x4d3910, &e); }
    int32_t ability(Employee& e) override { return whole(0x4d4000, &e); }
    int32_t skill(Employee& e) override { return whole(0x4d3f90, &e); }
    int32_t health(Employee& e) override { return whole(0x4d3fe0, &e); }

    int32_t count_unemployed(Role role) override { return whole(0x48a200, &game(), role); }
    Person* find_unemployed(Role role) override { return object<Person>(0x48a270, &game(), role); }
    Person* find_free(Role role) override { return object<Person>(0x483c90, &game(), role, 1); }
    Person* find_official(int32_t office) override { return object<Person>(0x48b960, &game(), office); }
    int32_t on_the_way(Job job, Role role, Building& b, int32_t company) override { return whole(0x48a130, &game(), job, role, &b, company); }
    int32_t count_visitors(Building& b, Role role) override { return whole(0x4d2ae0, &b, role); }
    Person* visitor(Building& b, int32_t position) override { return object<Person>(0x4d2a60, &b, position); }
    bool is_being_abducted(Person& p) override { return on(0x50bba0, &p); }
    void set_job(Person& p, Job job) override { on(0x50e850, &p, job); }
    void go_to(Person& p, Errand errand, Building& b) override { on(0x507e20, &p, errand, &b); }
    void settle_in(Person& p, Building& b) override { on(0x50a080, &p, &b); }
    void send_official(Person& p, Restaurant& r, int32_t office, int32_t company) override { on(0x50b5e0, &p, &r, office, company, 1); }
    void send_courier(Person& p, Restaurant& r, Job job) override { on(0x50b680, &p, &r, job); }
    void send_armed(Person& p, Restaurant& r, Job job) override { on(0x50bed0, &p, &r, job); }
    void send_bomber(Person& p, Building& b) override { on(0x50be30, &p, &b); }
    void send(Person& p, Restaurant& r, Job job) override { on(0x50be60, &p, &r, job); }
} g_ports;

// Original functions with arguments that they do not use, or with results through pointers.
Rivals& self(const Call& c) { return ref<Rivals>(c.r.ecx); }
void inspect_if_bad(Call& c) { c.r.eax = uint32_t(self(c).order_inspection(ref<Company>(c.args[0]), ref<Restaurant>(c.args[2]))); }
void choose_victim(Call& c) { c.r.eax = to_guest(self(c).choose_victim(int32_t(c.args[0]))); }
void position_on_map(Call& c) {
    const MapPosition p = map_position(ref<Map>(c.args[0]), int32_t(c.args[1]), int32_t(c.args[2]));
    ref<int32_t>(c.args[3]) = p.column;
    ref<int32_t>(c.args[4]) = p.row;
}

constexpr Replacement kFunctions[] = {
    native<&Rivals::start_game>(0x4f6e70, "start_game", {0x83, 0xec, 0x08, 0x8b, 0x15}),
    native<&Rivals::find_companies>(0x4f6fb0, "find_companies", {0x53, 0x56, 0x57, 0x33, 0xdb}),
    native<&Rivals::stop_thinking>(0x4f7020, "stop_thinking", {0x53, 0x56, 0x57, 0x8b, 0xf1}),
    native<&Rivals::go_on_thinking>(0x4f7080, "go_on_thinking", {0xc7, 0x41, 0x08, 0x00, 0x00}),
    native<&Rivals::run>(0x4f7090, "run", {0x83, 0xec, 0x18, 0x53, 0x55}),
    native<&Rivals::favourite_style>(0x4f7320, "favourite_style", {0x81, 0xec, 0x24, 0x01, 0x00}),
    native<&Rivals::open_restaurant>(0x4f7420, "open_restaurant", {0x6a, 0xff, 0x68, 0xcb, 0xa0}),
    native<&Rivals::open_warehouse>(0x4f7710, "open_warehouse", {0x6a, 0xff, 0x68, 0xeb, 0xa0}),
    native<&Rivals::change>(0x4f78e0, "change", {0x56, 0x8b, 0x74, 0x24, 0x0c}),
    native<&Rivals::give_up_worst>(0x4f7920, "give_up_worst", {0x83, 0xec, 0x20, 0x53, 0x8b}),
    native<&Rivals::count_guests_nearby>(0x4f7a00, "count_guests_nearby", {0x53, 0x8b, 0x5c, 0x24, 0x0c}),
    native<&Rivals::daily_costs>(0x4f7a50, "daily_costs", {0x83, 0xec, 0x14, 0x8b, 0x44}),
    native<&Rivals::dismiss_all>(0x4f7b50, "dismiss_all", {0x53, 0x8b, 0x5c, 0x24, 0x08}),
    native<&Rivals::last_profits>(0x4f7b90, "last_profits", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    native<&Rivals::improve_staff>(0x4f7c30, "improve_staff", {0x53, 0x55, 0x56, 0x8b, 0x74}),
    native<&Rivals::find_applicants>(0x4f7cb0, "find_applicants", {0x83, 0xec, 0x08, 0x53, 0x8b}),
    native<&Rivals::hire_best>(0x4f7dd0, "hire_best", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    native<&Rivals::hire_guard>(0x4f7e80, "hire_guard", {0x8b, 0x0d, 0x70, 0xc6, 0x57}),
    native<&Rivals::buy_restaurant>(0x4f7ed0, "buy_restaurant", {0x83, 0xec, 0x58, 0x8b, 0x44}),
    native<&Rivals::best_restaurant_site>(0x4f8240, "best_restaurant_site", {0x83, 0xec, 0x34, 0x8b, 0x44}),
    native<&Rivals::best_police_site>(0x4f8510, "best_police_site", {0x55, 0x8b, 0xec, 0x83, 0xe4}),
    native<&Rivals::random_police_site>(0x4f8710, "random_police_site", {0x83, 0xec, 0x24, 0x53, 0x55}),
    native<&Rivals::cheapest_site>(0x4f88c0, "cheapest_site", {0x83, 0xec, 0x1c, 0x8b, 0x4c}),
    native<&Rivals::cheapest_warehouse>(0x4f89d0, "cheapest_warehouse", {0x83, 0xec, 0x14, 0x8b, 0x4c}),
    native<&Rivals::give_first_restaurant>(0x4f8a80, "give_first_restaurant", {0x83, 0xec, 0x10, 0x53, 0x8b}),
    native<&Rivals::bribe_mayor>(0x4f8bf0, "bribe_mayor", {0x83, 0xec, 0x20, 0x53, 0x55}),
    native<&Rivals::plan_shifts>(0x4f8d40, "plan_shifts", {0x6a, 0xff, 0x68, 0x08, 0xa1}),
    native<&Rivals::furnish>(0x4fb660, "furnish", {0xb8, 0x34, 0x19, 0x00, 0x00}),
    {0x4fba90, "map_position", {0x83, 0xec, 0x0c, 0x8d, 0x44}, position_on_map, 20, true},
    native<describe_room>(0x4fbae0, "describe_room", {0x83, 0xec, 0x4c, 0xba, 0x50}),
    native<&Rivals::invent_recipe>(0x4fc0f0, "invent_recipe", {0x64, 0xa1, 0x00, 0x00, 0x00}),
    native<&Rivals::invent_missing_recipe>(0x4fc290, "invent_missing_recipe", {0x64, 0xa1, 0x00, 0x00, 0x00}),
    native<&Rivals::choose_menu>(0x4fc3b0, "choose_menu", {0x8b, 0x44, 0x24, 0x04, 0x55}),
    native<&Rivals::review_menu>(0x4fc470, "review_menu", {0x8b, 0x44, 0x24, 0x04, 0x53}),
    native<&Rivals::remove_unused_recipes>(0x4fc560, "remove_unused_recipes", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    native<&Rivals::review_menu_daily>(0x4fc5f0, "review_menu_daily", {0x56, 0x8b, 0xf1, 0x8b, 0x0d}),
    native<&Rivals::check_restaurants>(0x4fc630, "check_restaurants", {0x51, 0x53, 0x8b, 0x5c, 0x24}),
    native<&Rivals::step_aside>(0x4fc7a0, "step_aside", {0x56, 0x8b, 0xf1, 0xff, 0x15}),
    native<&Rivals::enlarge_if_worthwhile>(0x4fc7d0, "enlarge_if_worthwhile", {0x83, 0xec, 0x2c, 0x53, 0x56}),
    native<&Rivals::give_up>(0x4fc990, "give_up", {0x8b, 0x44, 0x24, 0x08, 0x55}),
    native<&Rivals::close_down>(0x4fca30, "close_down", {0x51, 0x53, 0x8b, 0x5c, 0x24}),
    native<&Rivals::anger_by_loss>(0x4fcc00, "anger_by_loss", {0x56, 0x8b, 0x74, 0x24, 0x08}),
    native<&Rivals::change_anger>(0x4fcc30, "change_anger", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    native<&Rivals::choose_music>(0x4fccb0, "choose_music", {0x83, 0xec, 0x48, 0x53, 0x8b}),
    native<&Rivals::check_headquarters>(0x4fce20, "check_headquarters", {0x83, 0xec, 0x1c, 0x8b, 0x44}),
    native<&Rivals::give_headquarters>(0x4fd0a0, "give_headquarters", {0x55, 0x56, 0x8b, 0x74, 0x24}),
    native<&Rivals::build_headquarters>(0x4fd0f0, "build_headquarters", {0x8b, 0x0d, 0x70, 0xc6, 0x57}),
    native<&Rivals::check_stores>(0x4fd190, "check_stores", {0x83, 0xec, 0x10, 0x53, 0x8b}),
    native<&Rivals::supply>(0x4fd310, "supply", {0x83, 0xec, 0x10, 0x8b, 0x44}),
    native<&Rivals::fight_vermin>(0x4fd520, "fight_vermin", {0x83, 0xec, 0x0c, 0x53, 0x56}),
    native<&Rivals::annoy>(0x4fd610, "annoy", {0x51, 0x53, 0x55, 0x8b, 0xd9}),
    native<&Rivals::send_courier>(0x4fd9b0, "send_courier", {0x51, 0x53, 0x55, 0x56, 0x8b}),
    {0x4fdb20, "order_inspection", {0x51, 0x53, 0x55, 0x56, 0x57}, inspect_if_bad, 12, true},
    {0x4fdbe0, "choose_victim", {0x81, 0xec, 0xd0, 0x00, 0x00}, choose_victim, 8, true},
    native<static_cast<int32_t (Rivals::*)(Company&, Restaurant&, int32_t)>(&Rivals::order_inspection)>(0x4fdcf0, "order_inspection", {0x83, 0xec, 0x0c, 0x53, 0x55}),
    native<&Rivals::send_punk>(0x4fde00, "send_punk", {0x8b, 0x0d, 0x70, 0xc6, 0x57}),
    native<&Rivals::send_punks>(0x4fdf00, "send_punks", {0x53, 0x55, 0x8b, 0x6c, 0x24}),
    native<&Rivals::check_guards>(0x4fe040, "check_guards", {0x83, 0xec, 0x78, 0x8b, 0x44}),
    native<&Rivals::place_guard>(0x4fe300, "place_guard", {0x8b, 0x44, 0x24, 0x04, 0x53}),
    native<&Rivals::withdraw_guard>(0x4fe370, "withdraw_guard", {0x53, 0x8b, 0x5c, 0x24, 0x08}),
    native<&Rivals::work_hour>(0x4fe420, "work_hour", {0x81, 0xec, 0xa0, 0x01, 0x00}),
    native<&Rivals::advertise>(0x4fe570, "advertise", {0x53, 0x8b, 0x5c, 0x24, 0x08}),
    native<&Rivals::improve_advertising>(0x4fe5f0, "improve_advertising", {0x81, 0xec, 0x6c, 0x01, 0x00}),
    native<&Rivals::share_advertising_money>(0x4fe870, "share_advertising_money", {0x81, 0xec, 0x34, 0x03, 0x00}),
    native<&Rivals::hire_crook>(0x4fea70, "hire_crook", {0x53, 0x8b, 0x5c, 0x24, 0x0c}),
    native<&Rivals::instruct_manager>(0x4febb0, "instruct_manager", {0x8b, 0x44, 0x24, 0x04, 0x56}),
    native<&Rivals::check_protection>(0x4fecc0, "check_protection", {0x51, 0x8b, 0x44, 0x24, 0x08}),
    native<&Rivals::extort>(0x4fee30, "extort", {0x51, 0x8b, 0x44, 0x24, 0x0c}),
    native<&Rivals::send_thugs>(0x4fefb0, "send_thugs", {0x51, 0x53, 0x55, 0x8b, 0x6c}),
    native<&Rivals::kidnap>(0x4ff080, "kidnap", {0x8b, 0x44, 0x24, 0x04, 0x83}),
    native<&Rivals::destroy>(0x4ff200, "destroy", {0x53, 0x55, 0x56, 0x57, 0x8b}),
    native<&Rivals::remove_guards>(0x4ff390, "remove_guards", {0x53, 0x55, 0x56, 0x8b, 0x74}),
    native<static_cast<bool (Rivals::*)(Company&, Restaurant&)>(&Rivals::send_gangster)>(0x4ff4c0, "send_gangster", {0x56, 0x57, 0x8b, 0x7c, 0x24}),
    native<static_cast<bool (Rivals::*)(Company&, Building&)>(&Rivals::send_gangster)>(0x4ff530, "send_gangster", {0x56, 0x57, 0x8b, 0x7c, 0x24}),
    native<&Rivals::send_thug>(0x4ff5d0, "send_thug", {0x56, 0x57, 0x8b, 0x7c, 0x24}),
    native<&Rivals::can_afford>(0x4ff650, "can_afford", {0x56, 0x57, 0x8b, 0x7c, 0x24}),
    native<&Rivals::set_prices>(0x4ff6e0, "set_prices", {0x81, 0xec, 0xd0, 0x01, 0x00}),
    native<&Rivals::manage_gangsters>(0x4ff8b0, "manage_gangsters", {0x51, 0x8b, 0x44, 0x24, 0x08}),
    native<&Rivals::restart>(0x4ff9e0, "restart", {0x56, 0x57, 0x8b, 0x7c, 0x24}),
    native<&Rivals::sleep>(0x4ffa60, "sleep", {0x56, 0x8b, 0xf1, 0x8b, 0x0d}),
    native<&Rivals::sleep_for>(0x4ffa90, "sleep_for", {0x56, 0x8b, 0xf1, 0x8b, 0x0d}),
    native<&Rivals::improve_security>(0x4ffad0, "improve_security", {0x83, 0xec, 0x14, 0xa1, 0x70}),
    native<&Rivals::place_police>(0x4ffbe0, "place_police", {0x83, 0xec, 0x10, 0x53, 0x55}),
    native<&Rivals::add_ovens>(0x4ffcb0, "add_ovens", {0x64, 0xa1, 0x00, 0x00, 0x00}),
    native<&Rivals::enlarge_if_crowded>(0x4ffe00, "enlarge_if_crowded", {0x83, 0xec, 0x20, 0xb9, 0x08}),
    native<&Rivals::change_anger_of>(0x4ffeb0, "change_anger_of", {0x8b, 0x44, 0x24, 0x04, 0x56}),
    native<&Rivals::replace_victim>(0x4ffef0, "replace_victim", {0x51, 0x53, 0x8b, 0x5c, 0x24}),
    native<&Rivals::sleep_at_start>(0x500030, "sleep_at_start", {0x53, 0x8b, 0xd9, 0x56, 0x57}),
    native<&Rivals::put_up_posters>(0x500070, "put_up_posters", {0x83, 0xec, 0x24, 0xa1, 0x70}),
    native<&Rivals::put_up_poster>(0x5001f0, "put_up_poster", {0x6a, 0xff, 0x68, 0xcb, 0xa1}),
    native<&Rivals::give_from_reserve>(0x5003e0, "give_from_reserve", {0x8b, 0x54, 0x24, 0x04, 0x56}),
    native<&Rivals::restaurant>(0x500e80, "restaurant", {0x8b, 0x44, 0x24, 0x04, 0x8b}),
    native<&Rivals::choose_plan>(0x500ec0, "choose_plan", {0x83, 0xec, 0x10, 0x56, 0x57}),
    native<&Rivals::intend>(0x500f40, "intend", {0x51, 0x8b, 0x44, 0x24, 0x14}),
    native<&Rivals::forget>(0x500fd0, "forget", {0x8b, 0x44, 0x24, 0x08, 0x57}),
    native<&Rivals::forget_plan>(0x501040, "forget_plan", {0x53, 0x8b, 0x5c, 0x24, 0x10}),
    native<&Rivals::choose_from_group>(0x5010b0, "choose_from_group", {0x81, 0xec, 0xe0, 0x00, 0x00}),
    native<&Rivals::rate>(0x5012d0, "rate", {0x53, 0x55, 0x56, 0x57, 0x8b}),
    native<&Rivals::carry_out>(0x5016c0, "carry_out", {0xa1, 0x90, 0x24, 0x57, 0x00}),
    native<&Rivals::random_restaurant>(0x501980, "random_restaurant", {0x8b, 0x44, 0x24, 0x04, 0x56}),
};
} // namespace

std::span<const Replacement> rivals_functions() { return kFunctions; }
void install_rivals_ports() {
    set_game_slot(&ref<const sim::Ptr<sim::Game>>(kGame));
    set_rival_ports(g_ports);
}
void install_rivals() {
    install_rivals_ports();
    install(rivals_functions());
}
} // namespace pc2::port
