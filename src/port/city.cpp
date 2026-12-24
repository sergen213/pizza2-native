#include "sim/city.h"
#include "port/bind.h"
#include "port/internal.h"
#include "port/port.h"
#include "sim/advertising.h"
#include "sim/city_ports.h"
#include "sim/game.h"
#include "sim/ingredient.h"
#include "sim/settings.h"
#include "sim/stream.h"

namespace pc2::port {
using namespace guest;
namespace {
using namespace sim;
template <class T> addr at(T& object) { return to_guest(&object); }
template <class T> T& global(addr a) { return *ref<sim::Ptr<T>>(a); }

constexpr addr kGame = 0x57c670, kMenu = 0x57c5e0, kSound = 0x57ba0c, kNames = 0x57ba10, kMaps = 0x57c5cc, kSettings = 0x57bb20;
constexpr addr kNew = 0x54e221;
constexpr uint32_t kCallingThread = uint32_t(-1);

addr game_at() { return ref<addr>(kGame); }
addr computer_players() { return ref<addr>(game_at() + 0x90); }
addr missions() { return address_of(game().players()[0]->missions().get()); }
void write_out(addr stream, const void* from, uint32_t bytes) { thiscall(0x54cc2b, stream, {to_guest(from), bytes}); }

class FileWriter final : public Writer {
public:
    explicit FileWriter(addr stream) : stream(stream) {}
    void write(const void* from, uint32_t bytes) override {
        if (reinterpret_cast<uintptr_t>(from) < kArenaEnd) return write_out(stream, from, bytes);
        const StackMemory copy(bytes); // single numbers
        std::memcpy(ptr(copy.at()), from, bytes);
        write_out(stream, ptr(copy.at()), bytes);
    }
    const addr stream;
};
class CityFileReader final : public LineReader {
public:
    CityFileReader(addr archive, addr file) : archive_(archive), file_(file) {}
    bool next_line(char (&line)[kLongestLine]) override {
        const StackMemory text(kLongestLine);
        if (int32_t(thiscall(0x402840, archive_, {text.at(), kLongestLine, file_})) == -1) return false;
        std::strcpy(line, ptr<char>(text.at()));
        return true;
    }
    void unknown_word(const char* word) override {
        const StackMemory text(64);
        std::strcpy(ptr<char>(text.at()), word);
        call(0x403510, {0x56ce10, text.at()});
    }
private:
    addr archive_, file_;
};

struct Ports final : CityPorts {
    // Buildings
    int32_t x_of(Building& b) override { return int32_t(thiscall(0x4d2320, at(b))); }
    int32_t y_of(Building& b) override { return int32_t(thiscall(0x4d2360, at(b))); }
    bool can_be_bought(Building& b) override { return thiscall(0x4d2fd0, at(b)); }
    bool looks_like_empty_restaurant(Building& b) override { return thiscall(0x4d2e40, at(b)); }
    int32_t size_of(Building& b) override { return int32_t(thiscall(0x4d2e80, at(b))); }
    void evict(Building& b) override { thiscall(0x4d2f10, at(b)); }
    void put_owner(Building& b, Map& map, int32_t company) override { thiscall(0x4d3020, at(b), {at(map), uint32_t(company)}); }
    void change(Building& b, BuildingType type, int32_t sprite) override { thiscall(0x4d2420, at(b), {uint32_t(type), uint32_t(sprite)}); }
    void save(Building& b, Writer& to) override { thiscall(0x4d1fe0, at(b), {static_cast<FileWriter&>(to).stream}); }
    List* buildings_of(City& city, BuildingType type, Building* except, bool for_sale) override {
        return ptr<List>(thiscall(0x4d59c0, at(city), {uint32_t(type), to_guest(except), for_sale}));
    }
    void share_guests(Building& b) override { thiscall(0x48c6d0, game_at(), {at(b)}); }
    void leave_page_of(Building& b) override {
        constexpr int32_t kBuildingPage = 0x14;
        constexpr uint32_t kSizeButton = 0x3fd;
        const addr g = game_at();
        if (ref<int32_t>(g + 0x2d8) != kBuildingPage || !thiscall(0x482910, g) || ref<addr>(g + 0x218) != at(b)) return;
        thiscall(0x482880, g);
        ref<addr>(g + 0x218) = 0;
        int32_t* const views = ptr<int32_t>(g + 0x298);
        int32_t* const last_views = ptr<int32_t>(g + 0x2b8);
        const int32_t view = ref<int32_t>(g + 0x290);
        last_views[view] = views[view];
        views[view] = 1;
        thiscall(0x523d60, ref<addr>(kMenu), {thiscall(0x484650, g, {0})});
        const addr buttons = ref<addr>(g + 0x260);
        for (const addr change : {0x52ff50u, 0x531620u, 0x5316f0u}) thiscall(change, buttons, {kSizeButton, 0});
    }
    void refresh_small_map() override { thiscall(0x48b600, game_at()); }
    // Maps
    Point place(Map& map, int32_t cell) override {
        const StackMemory p(8);
        thiscall(0x4f34f0, at(map), {uint32_t(cell), p.at(), p.at(4)});
        return {ref<int32_t>(p.at()), ref<int32_t>(p.at(4))};
    }
    int32_t distance(Map& map, Node& from, Node& to) override { return int32_t(thiscall(0x4f14a0, at(map), {at(from), at(to), 0})); }
    int32_t id_of(Map& map) override { return int32_t(thiscall(0x4eacb0, ref<addr>(kMaps), {at(map)})); }
    void run_animation(Object& set, int32_t animation, int32_t sequence) override { thiscall(0x533aa0, at(set), {uint32_t(animation), uint32_t(sequence)}); }
    void stop_animation(Object& set, int32_t animation) override { thiscall(0x533a70, at(set), {uint32_t(animation)}); }
    // Advertising
    int32_t radius(Advertising& a) override { return int32_t(thiscall(0x4e4490, at(a))); }
    int32_t attraction(Advertising& a, int32_t company, int32_t group) override { return int32_t(thiscall(0x50f870, at(a), {uint32_t(company), uint32_t(group)})); }
    addr plane_set() { return ref<addr>(ref<addr>(kMaps) + 0x2c3d4); }
    uint32_t plane_animation(int32_t plane) { return ref<uint32_t>(ref<addr>(kMaps) + 0x2c41c + uint32_t(plane) * 4); }
    Box plane_box(int32_t plane) override {
        const StackMemory box(sizeof(Box));
        const uint32_t animation = plane_animation(plane);
        thiscall(0x534060, plane_set(), {animation, box.at(0), box.at(4), box.at(8), box.at(12)});
        thiscall(0x5340d0, plane_set(), {animation, box.at(8), box.at(12)});
        return ref<Box>(box.at());
    }
    void place_plane(int32_t plane, double x, double y, int32_t direction) override {
        uint32_t w[4];
        std::memcpy(w, &x, 8);
        std::memcpy(w + 2, &y, 8);
        const uint32_t animation = plane_animation(plane);
        thiscall(0x534320, plane_set(), {animation, w[0], w[1], w[2], w[3]});
        thiscall(0x533aa0, plane_set(), {animation, uint32_t(direction)});
    }
    Point view_size() override { return {ref<int32_t>(0x571958), ref<int32_t>(0x57195c)}; }
    // Restaurants, warehouses and companies
    int32_t rating(Restaurant& r, int32_t group) override { return int32_t(thiscall(0x47a3b0, at(r), {uint32_t(group), 1})); }
    int32_t room_rating(Restaurant& r) override { return int32_t(thiscall(0x478be0, at(r), {uint32_t(-1)})); }
    int32_t violation(Restaurant& r, Office o) override {
        constexpr addr kCheck[kOffices] = {0x47ff10, 0x47ffb0, 0x480010};
        return int32_t(thiscall(kCheck[size_t(o)], at(r)));
    }
    void reopen(Restaurant& r) override { thiscall(0x47fb40, at(r)); }
    void refresh(Restaurant& r) override { thiscall(0x47fb70, at(r)); }
    int32_t open_restaurant(City& city, Building& b, Company& c) override {
        return int32_t(thiscall(0x4f7420, computer_players(), {uint32_t(city.number()), at(b), uint32_t(c.player_number()), 0, 1}));
    }
    int32_t open_warehouse(City& city, Building& b, Company& c) override {
        return int32_t(thiscall(0x4f7710, computer_players(), {uint32_t(city.number()), at(b), uint32_t(c.number()), 0, 1}));
    }
    double best_pizza_price(City& city, int32_t group) override {
        thiscall(0x489070, game_at(), {at(city), uint32_t(group)});
        return take_float();
    }
    void favourite_ingredients(Company& c, int32_t& first, int32_t& second) override {
        const StackMemory out(8);
        thiscall(0x4e2a90, at(c), {out.at(), out.at(4)});
        first = ref<int32_t>(out.at());
        second = ref<int32_t>(out.at(4));
    }
    int32_t favourite_kind(Company& c) override { return int32_t(thiscall(0x4e2b70, at(c))); }
    static bool pay(Company& c, uint32_t what, float amount) { return uint8_t(thiscall(0x4e0b60, at(c), {what, bits(amount), 1, uint32_t(-1)})); }
    bool pay_police(Company& c, float amount) override { return pay(c, 0x15, amount); }
    bool pay_mayor(Company& c, float amount) override { return pay(c, 0x14, amount); }
    void earn_prize(Company& c, float amount) override { thiscall(0x4e0c40, at(c), {0x18, bits(amount), uint32_t(-1), 0}); }
    void lose_official_favour(Company& c) override { thiscall(0x4e3f50, at(c)); }
    int32_t contest_rating(Company& c, int32_t group) override {
        const addr recipe = c.contest_recipe().value;
        thiscall(0x512620, recipe, {uint32_t(c.number())});
        return int32_t(thiscall(0x5104d0, recipe, {uint32_t(group)}));
    }
    int32_t staff_in(Company& c, Role role) override { return int32_t(thiscall(0x4e1d40, at(c), {uint32_t(role)})); }
    int32_t colour_index(Company& c) override { return int32_t(thiscall(0x4e2250, at(c))); }
    // Computer players
    void was_inspected(int32_t company) override { thiscall(0x4fcc00, computer_players(), {uint32_t(company)}); }
    void extension_done(Restaurant& r) override { thiscall(0x4fc7d0, computer_players(), {at(r), 0}); }
    void give_headquarters(Company& c, City& city, int32_t level) override { thiscall(0x4fd0a0, computer_players(), {at(c), at(city), uint32_t(level)}); }
    void give_restaurant(int32_t company, int32_t size, int32_t is_built, int32_t interior) override {
        thiscall(0x4f8a80, computer_players(), {uint32_t(company), uint32_t(size), uint32_t(is_built), uint32_t(interior)});
    }
    // People
    Person* new_person(City& city, Role role, int32_t look) override {
        return ptr<Person>(thiscall(0x504610, call(kNew, {0x16c}), {uint32_t(role), uint32_t(city.number()), uint32_t(look), 0, uint32_t(-1)}));
    }
    void add(Person& p) override { thiscall(0x482790, game_at(), {at(p)}); }
    void name_at_random(Person& p, int32_t look) override { thiscall(0x403020, ref<addr>(kNames), {uint32_t(look), to_guest(p.name())}); }
    void name_with_role(Person& p) override {
        const addr role = p.role() == Role::Gangster ? 0x582eec : p.role() == Role::Thug ? 0x582dd0 : 0x582418;
        thiscall(0x4030f0, ref<addr>(kNames), {uint32_t(p.look()), to_guest(p.name()), ref<addr>(role)});
    }
    int32_t unemployed(Role role) override { return int32_t(thiscall(0x48a200, game_at(), {uint32_t(role)})); }
    void visit(Person& p, Restaurant& r, int32_t purpose) override { thiscall(0x50b5e0, at(p), {at(r), uint32_t(purpose), uint32_t(-1), 0}); }
    void appear_at(Person& p, Building& b) override { thiscall(0x50e730, at(p), {at(b), 1}); }
    void set_state(Person& p, State s) override { thiscall(0x50e890, at(p), {uint32_t(s)}); }
    void set_job(Person& p, Job j) override { thiscall(0x50e850, at(p), {uint32_t(j)}); }
    void carry_goods(Person& p) override { thiscall(0x50e4c0, at(p), {0x10}); }
    void take_weapon(Person& p) override { thiscall(0x50b6d0, at(p), {thiscall(0x50e810, at(p))}); }
    void go_to_event(Person& p) override { thiscall(0x50e4e0, at(p)); }
    void end_event(Person& p) override { thiscall(0x50e520, at(p)); }
    List* free_guests() override { return ptr<List>(thiscall(0x48c340, game_at())); }
    void send_travelling(int32_t guests) override { thiscall(0x48c400, game_at(), {uint32_t(guests), uint32_t(-1), 0}); }
    // Those who look for work
    int32_t applicants(City& city, int32_t profession) override { return int32_t(thiscall(0x4d6ba0, at(city), {uint32_t(profession)})); }
    void new_applicant(City& city, int32_t profession) override { thiscall(0x4d4940, at(city), {uint32_t(profession)}); }
    void remove_applicant(City& city, Employee& e) override { thiscall(0x4d6c10, at(city), {address_of(&e)}); }
    void remove(Employee& e) override { thiscall(0x4d3e30, address_of(&e)); }
    // Texts, messages, windows and sound
    const char* supplier_name(int32_t index) override { return ptr<char>(ref<addr>(0x58325c + uint32_t(index) * 4)); }
    const char* event_name(int32_t event) override { return ptr<char>(ref<addr>(0x582fd8 + uint32_t(event) * 4)); }
    GameSettings& settings() override { return ref<GameSettings>(kSettings); }
    Medal* new_medal() override { return ptr<Medal>(thiscall(0x5019d0, call(kNew, {sizeof(Medal)}), {0})); }
    void announce_medal(MedalKind kind, Restaurant& r) override {
        const uint32_t picture = kind == MedalKind::BestRestaurant ? 0x11 : 0x12;
        call(0x54a980, {game_at() + 0x304, picture, 0, 4, 1, r.building().value, ref<addr>(0x581128), ref<addr>(0x5824e8)});
    }
    void announce_contest_winner(Company& c) override {
        constexpr uint32_t kLongest = 256;
        const StackMemory text(kLongest);
        std::snprintf(ptr<char>(text.at()), kLongest, ptr<char>(ref<addr>(0x5828b0)), c.name());
        call(0x48bf90, {game_at(), uint32_t(-1), 3, 1, 2, 0, ref<addr>(0x581744), text.at()});
    }
    void count_mission(Mission m) override { thiscall(0x502f10, missions(), {uint32_t(m), uint32_t(-1), uint32_t(-1)}); }
    void start_mission(Mission m) override { thiscall(0x503250, missions(), {uint32_t(m), uint32_t(-1)}); }
    void refresh(Page page) override {
        constexpr struct { uint32_t window, message; } kPages[] = {{0x264, 0xfffe79ee}, {0x25c, 0xfffe79e9}, {0x25c, 0xfffe79f3}};
        const auto [window, message] = kPages[int(page)];
        if (const addr w = ref<addr>(game_at() + window)) thiscall(0x5301c0, w, {message, 0x23, 0});
    }
    void say(Comment c) override {
        const addr sound = ref<addr>(kSound);
        if (c == Comment::BuildingDone) thiscall(0x548e00, sound, {0x16});
        else thiscall(0x5499f0, sound, {10, c == Comment::ViolationFound ? 0x0bu : 0x0cu, 1});
    }
    void play_siren() override { thiscall(0x548d90, ref<addr>(kSound)); }
    void destroy(Object& o) override { thiscall(ref<addr>(o.vtable()), at(o), {1}); }
} g_ports;

void save(Call& c) {
    FileWriter to(c.args[0]);
    ref<City>(c.r.ecx).save(to);
}
void read_file(Call& c) {
    const addr archive = c.args[0], file = thiscall(0x402290, archive, {c.args[1], 0});
    c.r.eax = 0;
    if (!file) return;
    CityFile city;
    CityFileReader reader(archive, file);
    read_city_file(city, reader);
    thiscall(0x402990, archive, {file});
    const addr result = call(kNew, {sizeof city});
    ref<CityFile>(result) = city;
    c.r.eax = result;
}
template <auto Fn> void bind(addr function, const char* name, std::array<uint8_t, 5> expected) {
    replace(function, name, expected, detail::Bound<Fn>::handle, detail::Bound<Fn>::bytes);
}
} // namespace

void install_city() {
    set_city_ports(g_ports);
    bind<&City::destroy>(0x4d73c0, "destroy city", {0x6a, 0xff, 0x68, 0xcc, 0x90});
    bind<&City::random_building>(0x4d74c0, "random building", {0x81, 0xec, 0x04, 0x04, 0x00});
    bind<&City::id_of>(0x4d75b0, "id of building", {0x8b, 0x44, 0x24, 0x04, 0x81});
    bind<&City::building>(0x4d75d0, "building by id", {0x8b, 0x44, 0x24, 0x04, 0x56});
    bind<&City::building_at>(0x4d7600, "building at place", {0x53, 0x55, 0x8b, 0xe9, 0x56});
    bind<&City::appeal>(0x4d7640, "appeal of ingredient", {0x83, 0xec, 0x08, 0x8b, 0x44});
    bind<&City::start_work>(0x4d77b0, "start building work", {0x83, 0xec, 0x0c, 0x53, 0x55});
    bind<&City::guests_by_day>(0x4d7d60, "guests by day", {0x83, 0xec, 0x18, 0x55, 0x8b});
    bind<&City::position_of>(0x4d7e90, "position of building", {0x53, 0x8b, 0x99, 0xc0, 0x0f});
    bind<&City::advertised_restaurants>(0x4d7ed0, "advertised restaurants", {0x6a, 0xff, 0x68, 0xeb, 0x90});
    bind<&City::best_sponsor>(0x4d8090, "best sponsor", {0xa1, 0x70, 0xc6, 0x57, 0x00});
    bind<&City::smallest_sponsor>(0x4d80e0, "smallest sponsor", {0x53, 0x55, 0x56, 0x57, 0x83});
    bind<&City::applicant>(0x4d8120, "applicant", {0x8b, 0x44, 0x24, 0x08, 0x8b});
    bind<&best_restaurant>(0x4d8140, "best restaurant", {0x83, 0xec, 0x10, 0x53, 0x55});
    bind<&best_room>(0x4d8220, "best room", {0x83, 0xec, 0x08, 0x53, 0x55});
    bind<&favourite_of>(0x4d82b0, "favourite restaurant", {0x53, 0x55, 0x8b, 0x6c, 0x24});
    bind<&City::guests_near>(0x4d8320, "guests near", {0x83, 0xec, 0x08, 0x8b, 0x44});
    bind<&City::buildings_near>(0x4d8470, "buildings near", {0x6a, 0xff, 0x68, 0x0b, 0x91});
    bind<&City::add_applicant>(0x4d8610, "add applicant", {0x56, 0x8b, 0xf1, 0x6a, 0x08});
    bind<&City::create_suppliers>(0x4d8650, "create suppliers", {0x83, 0xec, 0x0c, 0x53, 0x55});
    bind<&City::count>(0x4d8780, "count buildings", {0x51, 0x53, 0x8b, 0xd9, 0x56});
    bind<&City::nearest_department_store>(0x4d8be0, "nearest department store", {0x51, 0x8b, 0x44, 0x24, 0x08});
    bind<&City::add_people>(0x4d8c80, "add people", {0x64, 0xa1, 0x00, 0x00, 0x00});
    bind<&City::station_built>(0x4d8d30, "station built", {0x8b, 0x44, 0x24, 0x04, 0x8d});
    bind<&City::work_hour>(0x4d8d50, "hour of a city", {0x6a, 0xff, 0x68, 0xcc, 0x91});
    bind<&City::award_medals>(0x4d9780, "award medals", {0x64, 0xa1, 0x00, 0x00, 0x00});
    bind<&City::finish_inspection>(0x4d9a10, "finish inspection", {0x51, 0x53, 0x8b, 0x5c, 0x24});
    bind<&City::send_police>(0x4d9c00, "send police", {0x6a, 0xff, 0x68, 0x0b, 0x92});
    bind<&City::raid_for_gangsters>(0x4d9de0, "raid for gangsters", {0x83, 0xec, 0x0c, 0x53, 0x8b});
    bind<&City::raid_stockroom>(0x4d9ef0, "raid stock room", {0x83, 0xec, 0x0c, 0x53, 0x8b});
    bind<&City::raid>(0x4da000, "raid", {0x83, 0xec, 0x0c, 0x53, 0x8b});
    bind<&City::send_official>(0x4da110, "send official", {0x81, 0xec, 0xa8, 0x0f, 0x00});
    bind<&City::donate_to_mayor>(0x4da200, "donate to mayor", {0x8b, 0x44, 0x24, 0x04, 0x53});
    bind<&City::pay_police_donations>(0x4da2a0, "pay police donations", {0x51, 0x53, 0x8b, 0xd9, 0x56});
    bind<&City::pay_mayor_donations>(0x4da300, "pay mayor donations", {0x83, 0xec, 0x08, 0x53, 0x55});
    bind<&City::update_mayor_favour>(0x4da390, "update mayor favour", {0x51, 0x53, 0x55, 0x56, 0x57});
    bind<&City::work_day>(0x4da480, "day of a city", {0x51, 0x53, 0x55, 0x56, 0x8b});
    bind<&City::send_mayor>(0x4da550, "send mayor", {0x53, 0x56, 0x8b, 0xd9, 0x57});
    bind<&City::supplier>(0x4da630, "supplier", {0x8b, 0x44, 0x24, 0x04, 0x85});
    bind<&collect_customers>(0x4da650, "customers of supplier", {0x53, 0x56, 0x57, 0x8b, 0x7c});
    bind<&City::index_of>(0x4da690, "index of supplier", {0x8b, 0x54, 0x24, 0x04, 0x33});
    bind<&uses_supplier>(0x4da6b0, "company uses supplier", {0x8b, 0x44, 0x24, 0x08, 0x8b});
    bind<&City::inspection_share>(0x4da700, "inspection share", {0x53, 0x55, 0x8b, 0xe9, 0x56});
    bind<&City::police_share>(0x4da760, "police share", {0x53, 0x55, 0x8b, 0xe9, 0x56});
    bind<&City::adopt_favourites>(0x4da7c0, "adopt favourites", {0x51, 0x8b, 0x44, 0x24, 0x08});
    bind<&City::raise_favourite>(0x4da810, "raise favourite", {0x51, 0x53, 0x55, 0x56, 0x8b});
    bind<&City::missing_type>(0x4da880, "missing building type", {0x81, 0xec, 0x90, 0x00, 0x00});
    bind<&City::develop>(0x4daaf0, "develop city", {0x8b, 0x44, 0x24, 0x04, 0x83});
    bind<&City::open_stations>(0x4dae90, "open police stations", {0x83, 0xec, 0x14, 0x33, 0xd2});
    bind<&City::set_police_donation>(0x4db010, "police donation", {0x8b, 0x54, 0x24, 0x04, 0x8b});
    bind<&City::police_strength>(0x4db030, "police strength", {0x55, 0x56, 0x33, 0xd2, 0x8d});
    bind<&City::trend_appeal>(0x4db170, "trend appeal", {0x8b, 0x44, 0x24, 0x04, 0x8b});
    bind<&City::new_trend>(0x4db1d0, "new trend", {0x8b, 0x44, 0x24, 0x04, 0x53});
    bind<&City::new_kind_taste>(0x4db260, "new taste for ingredients", {0x53, 0x55, 0x56, 0x57, 0x33});
    bind<&City::police_attention_now>(0x4dbf50, "police attention", {0x8b, 0x44, 0x24, 0x04, 0x53});
    bind<&City::kind_appeal>(0x4dbfc0, "appeal of kind", {0x8b, 0x44, 0x24, 0x04, 0x8b});
    bind<&City::style_taste>(0x4dbff0, "taste for style", {0x8b, 0x44, 0x24, 0x08, 0x83});
    bind<&City::propose_settings>(0x4dc080, "propose settings", {0x8b, 0x81, 0x44, 0x03, 0x00});
    bind<&City::start_rival>(0x4dc0f0, "start rival", {0xa1, 0x70, 0xc6, 0x57, 0x00});
    bind<&City::send_suppliers>(0x4dc1a0, "send suppliers", {0x6a, 0xff, 0x68, 0x2b, 0x92});
    bind<&City::end_raid>(0x4dc330, "end raid", {0x51, 0x53, 0x55, 0x8b, 0xe9});
    bind<&City::show_signs>(0x4dc420, "show signs", {0x51, 0xa1, 0x70, 0xc6, 0x57});
    bind<&City::show_poster>(0x4dc540, "show poster", {0x51, 0xa1, 0x70, 0xc6, 0x57});
    bind<&City::event_count>(0x4dc660, "event count", {0x53, 0x56, 0x8b, 0x74, 0x24});
    bind<&City::temperature>(0x4dc6a0, "temperature", {0xa1, 0x70, 0xc6, 0x57, 0x00});
    bind<&City::set_owner>(0x4dc720, "set owner", {0x53, 0x8b, 0x5c, 0x24, 0x08});
    bind<&City::start_plane>(0x4dc760, "start plane", {0x83, 0xec, 0x18, 0xa1, 0xcc});
    bind<&City::rebuild_as>(0x4dc9a0, "rebuild", {0x53, 0x8b, 0x5c, 0x24, 0x0c});
    bind<&City::plan_event>(0x4dca00, "plan event", {0x56, 0x8b, 0xf1, 0x57, 0x8b});
    bind<&City::event_name>(0x4dca70, "event name", {0x8b, 0x81, 0xbc, 0x10, 0x00});
    bind<&City::start_event>(0x4dca80, "start event", {0x83, 0xec, 0x20, 0x53, 0x55});
    bind<&City::headquarters_finished>(0x4dcb30, "headquarters finished", {0x8b, 0x44, 0x24, 0x04, 0x56});
    bind<&City::swap_style_taste>(0x4dcb70, "swap taste for style", {0x53, 0x8b, 0x5c, 0x24, 0x0c});
    bind<&City::change_fashion>(0x4dcc20, "change fashion", {0x51, 0x53, 0x56, 0x57, 0x33});
    bind<&City::move_guests>(0x4dcd00, "move guests", {0x83, 0xec, 0x08, 0x53, 0x8b});
    bind<&City::start_contest>(0x4dce00, "start contest", {0x53, 0x56, 0x57, 0x83, 0xcf});
    bind<&City::finish_contest>(0x4dce70, "finish contest", {0x6a, 0xff, 0x68, 0x4e, 0x92});
    replace(0x4d7090, "save city", {0x83, 0xec, 0x14, 0x53, 0x56}, save, 4);
    replace(0x4db430, "read city file", {0xb8, 0xb4, 0x17, 0x00, 0x00}, read_file, 0);
}
} // namespace pc2::port
