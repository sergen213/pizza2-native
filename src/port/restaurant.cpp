#include "sim/restaurant.h"
#include "game/internal.h"
#include "port/bind.h"
#include "port/internal.h"
#include "port/port.h"
#include "sim/host.h"

namespace pc2::port {
using namespace guest;
namespace {
// The original's code and data that the restaurants still need. Nearly all of it lies outside their part of the program.
constexpr addr kPlayers = 0x90, kMessages = 0x304;                          // objects in or behind the game object
constexpr addr kSound = 0x57ba0c, kScreen = 0x58072c, kMaps = 0x57c5cc;     // objects behind these pointers
constexpr uint32_t kUsualPrice = uint32_t(-999), kEverything = uint32_t(-1);

uint32_t at(const void* p) { return to_guest(p); }

// A stream of the original's library.
struct Stream final : sim::SaveStream {
    const addr stream;
    explicit Stream(addr s) : stream(s) {}
    void read(void* to, uint32_t bytes) override {
        const StackMemory copy(bytes);          // to may lie on the native stack
        thiscall(0x54cbc1, stream, {copy.at(), bytes});
        std::memcpy(to, ptr(copy.at()), bytes);
    }
    void write(const void* from, uint32_t bytes) override {
        const StackMemory copy(bytes);
        std::memcpy(ptr(copy.at()), from, bytes);
        thiscall(0x54cc2b, stream, {copy.at(), bytes});
    }
    int version() override { return ref<int32_t>(0x57c668); }
};
addr stream_of(sim::SaveStream& s) { return static_cast<Stream&>(s).stream; }

struct Ports final : sim::RestaurantPorts {
    sim::Game& game() override { return *ref<Ptr<sim::Game>>(game::kGame); }
    addr game_field(uint32_t offset) { return game().field<addr>(offset); }
    addr players() { return game_field(kPlayers); }
    addr first_players(uint32_t offset) { return game().player(0)->field<addr>(offset); }

    void notify(Notice n) override {
        struct Message { Notice notice; uint32_t view, number; };
        constexpr Message kSent[] = {{Notice::Money, 0x264, 0xfffe79b8}, {Notice::Menu, 0x264, 0xfffe79a8}, {Notice::StaffHours, 0x264, 0xfffe796d}, {Notice::StaffHours, 0x25c, 0xfffe796d},
                                     {Notice::StaffLeft, 0x25c, 0xfffe79d7}, {Notice::Stock, 0x264, 0xfffe79f4}, {Notice::Rebuilt, 0x260, 0xfffe79f5}, {Notice::Rebuilt, 0x264, 0xfffe79fa}};
        for (const Message& m : kSent) if (const addr view = game_field(m.view); m.notice == n && view) thiscall(0x5301c0, view, {m.number, 0x23, 0});
    }
    void show_money(int64_t before, int64_t change) override {
        const addr display = game_field(0x2d9c);
        if (!display) return;
        const auto show = [&](int64_t v, uint32_t which) { thiscall(0x54bf70, display, {uint32_t(v), uint32_t(v >> 32), which}); };
        show(before, 0);
        show(ref<int64_t>(display + 0x1b0) + change, 1);
    }
    void mission_income(int32_t amount) override {
        for (const uint32_t mission : {0x14u, 0x17u}) thiscall(0x503250, first_players(0xa8), {mission, kEverything});
        for (const uint32_t mission : {0x14u, 0x17u}) thiscall(0x502f10, first_players(0xa8), {mission, uint32_t(amount), kEverything});
    }
    void left_debt(sim::Company& c) override { thiscall(0x4e3be0, at(&c)); }
    void raise(Alarm a, sim::Building& b) override {
        struct Text { uint32_t kind, importance, lines, seconds; addr title, text; };
        const auto text = [a]() -> Text {
            switch (a) {
            case Alarm::Victims: return {kEverything, 5, 4, 10, 0x582944, 0x581ff0};
            case Alarm::Vermin: return {kEverything, 5, 4, 10, 0x58112c, 0x580ee8};
            case Alarm::NoGuard: return {kEverything, 5, 4, 10, 0x5811a8, 0x581280};
            case Alarm::Fright: return {3, 4, 4, 1, 0x5828a8, 0x5819e8};
            }
            return {};
        }();
        const uint32_t number = uint32_t(a);
        if (a == Alarm::Fright ? thiscall(0x48c020, at(&game()), {number, at(&b)}) : thiscall(0x48c000, at(&game()), {number})) return;
        const uint32_t shown = call(0x48bf90, {at(&game()), text.kind, text.importance, text.lines, text.seconds, at(&b), ref<addr>(text.title), ref<addr>(text.text)});
        thiscall(0x48c040, at(&game()), {shown, number});
    }
    void stars_changed(sim::Restaurant& r, bool more) override {
        const addr text = ref<addr>(more ? 0x58262c : 0x5819e0);
        call(0x54a980, {at(&game()) + kMessages, more ? 0x13u : 0x14u, 0, 4, 1, at(r.building().get()), text, text, at(r.name())});
    }
    void change_reputation(int company, int amount) override { thiscall(0x4ffeb0, players(), {uint32_t(company), uint32_t(amount)}); }
    void play_sound(sim::Restaurant& r, int sound) override { thiscall(0x548210, ref<addr>(kSound), {at(&r), uint32_t(sound)}); }
    void say(sim::Restaurant& r, int kind, int phrase, bool man) override { thiscall(0x549970, ref<addr>(kSound), {at(&r), uint32_t(kind), uint32_t(phrase), man}); }
    void destroy(sim::Object* o) override { if (o) thiscall(ref<addr>(o->vtable()), at(o), {1}); }

    double accepted_price(sim::City& c, int type) override { thiscall(0x489070, at(&game()), {at(&c), uint32_t(type)}); return take_float(); }
    int count_pizzas(sim::Company& c) override { return int(thiscall(0x4ddde0, at(&c))); }
    sim::Pizza* pizza(sim::Company& c, int i) override { return ptr<sim::Pizza>(thiscall(0x4dde30, at(&c), {uint32_t(i)})); }
    double pizza_price(sim::Pizza& p, sim::Restaurant& r) override { thiscall(0x513bf0, at(&p), {at(&r), kUsualPrice}); return take_float(); }
    int pizza_rating(sim::Pizza& p, sim::Restaurant& r, int type, float price) override { return int(thiscall(0x513b00, at(&p), {at(&r), uint32_t(type), bits(price)})); }
    int32_t* pizza_amounts(sim::Pizza& p) override { return ptr<int32_t>(at(&p) + 0x64); }
    void remember_sale(sim::Pizza& p, sim::Order& o, sim::Restaurant& r) override { thiscall(0x50ff80, at(&p), {at(&o), at(&r)}); }
    void* campaign(sim::Company& c, int restaurant) override {
        const addr campaign = thiscall(0x4e34a0, at(&c), {uint32_t(restaurant)});
        return campaign && ref<int32_t>(campaign + 4) ? ptr(campaign) : nullptr;
    }
    int campaign_rating(void* campaign, int company, int type) override {
        return int(type == sim::kAll ? thiscall(0x50f840, at(campaign), {uint32_t(company)}) : thiscall(0x50f870, at(campaign), {uint32_t(company), uint32_t(type)}));
    }
    void menus_changed(sim::Company& c) override { thiscall(0x4ddd20, at(&c)); }
    double market_factor(sim::Company& c, sim::City& city, sim::Restaurant& r) override {
        const addr depot = thiscall(0x4e23b0, at(&c), {at(&r)});
        const addr offers = depot ? thiscall(0x4da630, at(&city), {ref<uint32_t>(depot + 0x30)}) : 0;
        thiscall(0x4e2410, at(&c), {at(&city), offers});
        return take_float();
    }
    double empty_stock(sim::Stock& s, sim::Company& c) override { thiscall(0x48c060, at(&game()), {at(&s), at(&c)}); return take_float(); }
    int guards_wanted(sim::Company& c) override { return int(thiscall(0x4e2280, at(&c))); }
    int count_guards_of(sim::Company& c, sim::Restaurant& r) override { return int(thiscall(0x4e2750, at(&c), {at(&r), sim::Person::Guard})); }
    sim::Account* company_account(sim::Company& c, int day) override { return ptr<sim::Account>(thiscall(0x4ddce0, at(&c), {uint32_t(day)})); }
    sim::Account* create_account(int day, int year) override { return ptr<sim::Account>(thiscall(0x4010f0, at(sim::host().allocate(sim::Account::kBytes)), {uint32_t(day), uint32_t(year)})); }
    int count_people(sim::Building& b, int kind) override { return int(thiscall(0x4d2ae0, at(&b), {uint32_t(kind)})); }
    int outside_temperature(sim::City& c) override { return int(thiscall(0x4dc6a0, at(&c))); }
    sim::List* homes_near(sim::City& c, sim::MapNode& node, int radius) override { return ptr<sim::List>(thiscall(0x4d8470, at(&c), {at(c.map().get()), 0, at(&node), uint32_t(radius), 0})); }
    sim::List* find_rivals(sim::City& c, sim::Building& b) override { return ptr<sim::List>(thiscall(0x4dd130, at(&c), {at(&b)})); }
    void set_sign(sim::City& c, sim::Building& b, int sign, bool visible) override { thiscall(visible ? 0x4d2d10 : 0x4d2d80, at(&b), {at(c.map().get()), uint32_t(sign)}); }
    void show_company_sign(sim::City& c, sim::Building& b, sim::Company& owner) override { thiscall(0x4dc420, at(&c), {1, at(&b), at(&owner)}); }
    void name_changed(sim::Building& b) override { thiscall(0x4d2600, at(&b)); }

    void draw_floor_plan(sim::Map& map, sim::FloorPlan& plan) override {
        const StackMemory copy(sizeof plan);    // the native stack is out of reach for original code
        std::memset(ptr(copy.at()), 0, sizeof plan);
        thiscall(0x4fbae0, players(), {at(&map), copy.at()});
        std::memcpy(&plan, ptr(copy.at()), sizeof plan);
    }
    void plan_to_map(sim::Map& map, int column, int row, int& map_column, int& map_row) override {
        const StackMemory out(8);
        thiscall(0x4fba90, players(), {at(&map), uint32_t(column), uint32_t(row), out.at(), out.at(4)});
        map_column = ref<int32_t>(out.at());
        map_row = ref<int32_t>(out.at(4));
    }
    int direction_of(sim::Furniture& f, int graphic) override { return int(thiscall(0x489b20, at(&game()), {uint32_t(graphic), uint32_t(f.type()), uint32_t(f.variant())})); }
    void set_picture(sim::Map& m, sim::Map::Tile& t, int picture) override { thiscall(0x4ed330, at(&m), {at(&t), uint32_t(picture), 1}); }
    void clear_tile(sim::Map& m, sim::Map::Tile& t) override { thiscall(0x4f5db0, at(&m), {at(&t)}); }
    void redraw(sim::Map& m, sim::Map::Tile& t, int half_width, int half_height) override {
        const StackMemory memory(16);
        auto* const rectangle = ptr<int32_t>(memory.at());
        thiscall(0x4f34c0, at(&m), {at(&t), memory.at(), memory.at(4)});
        const int x = rectangle[0] - m.field<int32_t>(0x24), y = rectangle[1] - m.field<int32_t>(0x28);
        rectangle[0] = x - half_width; rectangle[1] = y - half_height; rectangle[2] = x + half_width; rectangle[3] = y + half_height;
        thiscall(0x534e20, ref<addr>(kScreen), {memory.at()});
    }
    void redraw_table(sim::Map& m, sim::Map::Tile& t) override { thiscall(0x4f5bb0, at(&m), {at(&t)}); }
    void end_rebuilding_view() override { thiscall(0x4858d0, at(&game()), {0}); }
    int find_store_tiles(sim::Map& m, int32_t (&columns_and_rows)[160]) override {
        const StackMemory out(sizeof columns_and_rows + 8);
        const int count = std::min(int(thiscall(0x4f55e0, at(&m), {out.at()})), 80);
        std::memcpy(columns_and_rows, ptr(out.at()), size_t(count) * 8);
        return count;
    }
    sim::MapNode* random_node(sim::Map& m) override { return ptr<sim::MapNode>(thiscall(0x4f50d0, at(&m), {1, 0, 0})); }
    void tile_of(sim::Map& m, sim::MapNode& n, int& column, int& row) override {
        const StackMemory out(8);
        thiscall(0x4f4e90, at(&m), {uint32_t(n.x()), uint32_t(n.y()), out.at(), out.at(4), 1});
        column = ref<int32_t>(out.at());
        row = ref<int32_t>(out.at(4));
    }
    int path_length(sim::Map& m, sim::MapNode& from, sim::MapNode& to) override {
        const StackMemory path(0x320);
        return int(thiscall(0x4f14a0, at(&m), {at(&from), at(&to), path.at()}));
    }
    sim::List* tables_joined_to(sim::Map& m, sim::Furniture& f) override { return ptr<sim::List>(thiscall(0x4f2b60, at(&m), {at(&f), 0})); }
    void split_tables(sim::Map& m, sim::List* tables) override { thiscall(0x4f2fc0, at(&m), {0, at(tables)}); }
    void join_tables(sim::Map& m, sim::Restaurant& r) override { thiscall(0x4f2e50, at(&m), {at(&r), 1}); }
    sim::FurnitureType* furniture_type(sim::FurnitureKind kind, int style, int grade, int32_t& number) override {
        const StackMemory out(4);
        ref<int32_t>(out.at()) = number;
        auto* const type = ptr<sim::FurnitureType>(thiscall(0x489750, at(&game()), {uint32_t(kind), uint32_t(style), uint32_t(grade), out.at()}));
        number = ref<int32_t>(out.at());
        return type;
    }
    sim::Furniture* construct_furniture(void* memory, int type, int variant) override { thiscall(0x4e5d60, at(memory), {uint32_t(type), uint32_t(variant)}); return static_cast<sim::Furniture*>(memory); }
    double furniture_price(sim::FurnitureType& t, sim::Player& p) override { thiscall(0x4e4060, at(&t), {at(&p)}); return take_float(); }
    int furniture_value(sim::Furniture& f, sim::Player& p) override {
        const StackMemory value(4);
        thiscall(0x4e5f40, at(&f), {at(&p), value.at()});
        return ref<int32_t>(value.at());
    }
    void set_condition(sim::Furniture& f, int condition) override { thiscall(0x4e6300, at(&f), {uint32_t(condition)}); }
    void break_down(sim::Furniture& f, sim::Restaurant& r) override { thiscall(0x4e6170, at(&f), {at(&r)}); }
    void replace_broken(sim::Furniture& f, sim::Map& m) override { thiscall(0x4e6020, at(&f), {at(&m)}); }
    void unlink(sim::Furniture& f, sim::Map& m) override { thiscall(0x4e6340, at(&f), {at(&m)}); }

    sim::Map* load_map(void* memory, const char* file) override {
        const StackMemory name(64);
        std::strncpy(ptr<char>(name.at()), file, 63)[63] = 0;
        return ptr<sim::Map>(thiscall(0x4eb0f0, at(memory), {maps(), name.at()}));
    }
    addr maps() { return ref<addr>(kMaps); }
    addr list_of_maps() { return maps() + 0x2c3f8; }
    bool has_nodes(sim::Map& m) override { return thiscall(0x4f1250, at(&m), {1}) != 0; }
    void create_nodes(sim::Map& m, sim::Restaurant& r) override { thiscall(0x4f3200, at(&m), {at(&r)}); }
    void load_floor(sim::Map& m, const char* file) override {
        const StackMemory name(128);
        std::strncpy(ptr<char>(name.at()), file, 127)[127] = 0;
        thiscall(0x4f5660, at(&m), {name.at()});
    }
    void set_walls(sim::Map& m, int size, int kind) override { thiscall(0x4eb4f0, at(&m), {uint32_t(size), uint32_t(kind)}); }
    void add_map(sim::Map* m) override { ref<sim::List>(list_of_maps()).add(m); }
    void remove_map(sim::Map* m) override { ref<sim::List>(list_of_maps()).remove_item(at(m)); }
    int number_of_map(sim::Map* m) override { return ref<sim::List>(list_of_maps()).id_of(at(m)); }
    sim::Map* map_by_number(int number) override { return ptr<sim::Map>(thiscall(0x4eacd0, maps(), {uint32_t(number)})); }
    void show_map(sim::Map* m) override { thiscall(0x4858a0, at(&game()), {at(m)}); }
    void show_background(const char* file) override {
        const StackMemory name(64);
        std::strncpy(ptr<char>(name.at()), file, 63)[63] = 0;
        thiscall(0x4858d0, at(&game()), {name.at()});
    }
    void lock_views() override { thiscall(0x486be0, at(&game()), {0}); }
    void unlock_views() override { thiscall(0x486e00, at(&game())); }

    const char* restaurant_name(int i) override { return ptr<char>(ref<addr>(0x583078 + uint32_t(i) * 4)); }
    using Room = sim::Building::RentedRoom;
    Room* construct_room(void* memory, int size, int company) override { return ptr<Room>(thiscall(0x4e42f0, at(memory), {uint32_t(size), uint32_t(company)})); }
    void rent_room(Room& r, int size, int company) override { resize_room(r, size); thiscall(0x4e4760, at(&r), {uint32_t(company)}); }
    void resize_room(Room& r, int size) override { thiscall(0x4e43a0, at(&r), {uint32_t(size)}); }
    void building_is_free(sim::Building& b) override { thiscall(0x4d28b0, at(&b)); }
    void start_building(sim::City& c, sim::Building& b, int company) override { thiscall(0x4d77b0, at(&c), {at(&b), 1, uint32_t(company), kEverything, kEverything}); }
    sim::Account* load_account(void* memory, sim::SaveStream& s) override { return ptr<sim::Account>(thiscall(0x401000, at(memory), {stream_of(s)})); }
    void save_account(sim::Account& a, sim::SaveStream& s) override { thiscall(0x401200, at(&a), {stream_of(s)}); }
    sim::Furniture* load_furniture(void* memory, sim::SaveStream& s) override { return ptr<sim::Furniture>(thiscall(0x4e5dc0, at(memory), {stream_of(s)})); }
    void save_furniture(sim::Furniture& f, sim::SaveStream& s) override { thiscall(0x4e5e30, at(&f), {stream_of(s)}); }

    addr picture_of(sim::Furniture& f, sim::Map& m) { return thiscall(0x4eab50, maps(), {uint32_t(m.tile(f.tile()).contents->graphic())}); }
    sim::Box box_of(sim::Person& p, sim::Map& m) override {
        const StackMemory out(24);              // position, size, offset of the picture
        auto* const v = ptr<int32_t>(out.at());
        const addr pictures = at(p.sprite()->pictures().get());
        const uint32_t index = uint32_t(p.sprite()->index());
        thiscall(0x534370, pictures, {index, out.at(0), out.at(4)});
        thiscall(0x534060, pictures, {index, out.at(8), out.at(12), out.at(16), out.at(20)});
        thiscall(0x5340d0, pictures, {index, out.at(16), out.at(20)});
        const int left = v[0] + v[4] - m.field<int32_t>(0x24), top = v[1] + v[5] - m.field<int32_t>(0x28);
        return {left, top, left + v[2], top + v[3]};
    }
    void box_of(sim::Furniture& f, sim::Map& m, sim::Box& box) override {
        const addr picture = picture_of(f, m);
        if (!picture) return;
        const StackMemory out(24);              // position, size, offset
        auto* const v = ptr<int32_t>(out.at());
        thiscall(0x4ed780, at(&m), {at(&m.tile(f.tile())), picture, out.at(0), out.at(4)});
        thiscall(0x53d090, picture, {out.at(8), out.at(12)});
        thiscall(0x53d100, picture, {out.at(16), out.at(20)});
        box = {v[0] + v[4], v[1] + v[5], v[0] + v[4] + v[2], v[1] + v[5] + v[3]};
    }
    int tile_under(sim::Person& p, sim::Map& m) override {
        const StackMemory out(8);
        thiscall(0x533560, at(p.sprite()->pictures().get()), {uint32_t(p.sprite()->index()), out.at(0), out.at(4)});
        const addr tile = thiscall(0x4ed5a0, at(&m), {ref<uint32_t>(out.at(0)) + 0xa0, ref<uint32_t>(out.at(4)) + 0xd0, 1, 0});
        return ref<sim::Map::Tile>(tile).contents->index();
    }
    bool is_on_picture(sim::Furniture& f, sim::Map& m, int x, int y) override {
        const addr picture = picture_of(f, m);
        if (!picture) return false;
        const StackMemory out(8);
        thiscall(0x4ed780, at(&m), {at(&m.tile(f.tile())), picture, out.at(0), out.at(4)});
        const int left = ref<int32_t>(out.at(0)), top = ref<int32_t>(out.at(4));
        if (!ref<uint8_t>(picture + 0x39)) thiscall(0x53cea0, picture);     // loads it
        return thiscall(0x53a3f0, picture, {ref<uint32_t>(picture + 0x2c), uint32_t(x - left), uint32_t(y - top), 0}) != 0;
    }
    sim::Hit& picked() override { return ref<sim::Hit>(0x57c618); }
    int skill(sim::Employee& e) override { return int(thiscall(0x4d3f90, at(&e))); }
    int speed(sim::Employee& e) override { return int(thiscall(0x4d3fc0, at(&e))); }
    int health(sim::Employee& e) override { return int(thiscall(0x4d3fe0, at(&e))); }
    int ability(sim::Employee& e) override { return int(thiscall(0x4d4000, at(&e))); }
    int expected_wage(sim::Employee& e, sim::Player& p) override { return int(thiscall(0x4d3990, at(&e), {at(&p)})); }
    void set_wage(sim::Employee& e, int wage) override { thiscall(0x4d4160, at(&e), {uint32_t(wage)}); }
    void pay_wage(sim::Employee& e) override { thiscall(0x4d3cf0, at(&e)); }
    void set_off_duty(sim::Person& p, sim::Restaurant* r, bool off) override { thiscall(0x50e2a0, at(&p), {at(r), off}); }
    void send_to(sim::Person& p, int gait, sim::Building& b) override { thiscall(0x507e20, at(&p), {uint32_t(gait), at(&b)}); }
    void set_errand(sim::Person& p, int errand) override { thiscall(0x50e850, at(&p), {uint32_t(errand)}); }
    void set_activity(sim::Person& p, int activity) override { thiscall(0x50e890, at(&p), {uint32_t(activity)}); }
    void set_walking_speed(sim::Person& p, double speed) override { const auto b = std::bit_cast<uint64_t>(speed); thiscall(0x509130, at(&p), {uint32_t(b), uint32_t(b >> 32)}); }
    void set_carrying(sim::Person& p, bool carrying) override { thiscall(0x50e4c0, at(&p), {carrying}); }
    void stop_restocking(sim::Person& p, sim::Restaurant& r) override { thiscall(0x50bbf0, at(&p), {at(&r)}); }
    void stop_animation(sim::Person& p) override { thiscall(0x5090e0, at(&p)); }
    void stop_walking(sim::Person& p) override { thiscall(0x507a80, at(&p)); }
    bool is_walking(sim::Person& p) override { return thiscall(0x50e7a0, at(&p)) != 0; }
    void live_in(sim::Person& p, sim::Building* b) override { thiscall(0x50a0b0, at(&p), {0, at(b)}); }
    void show_bubble(sim::Person& p, int bubble) override { thiscall(0x507550, at(&p), {uint32_t(bubble)}); }
    void set_patience(sim::Person& p, int patience) override { thiscall(0x504a90, at(&p), {uint32_t(patience)}); }
    void remember_visit(sim::Person& p, sim::Restaurant& r, int rating) override { thiscall(0x5094a0, at(&p), {at(&r), uint32_t(rating)}); }
    sim::Map::Tile* leave_seat(sim::Person& p) override { return ptr<sim::Map::Tile>(thiscall(0x50ad00, at(&p))); }
    void set_dark(sim::Person& p, bool dark) override { thiscall(dark ? 0x509240 : 0x509220, at(&p)); }
    void place(sim::Person& p, sim::MapNode* n) override { thiscall(0x505e60, at(&p), {1, at(n)}); }
    void position(sim::Person& p, int& x, int& y) override {
        const StackMemory out(8);
        ref<int32_t>(out.at()) = x;
        ref<int32_t>(out.at(4)) = y;
        sim::Person::Sprite* const s = p.sprite().get();
        thiscall(0x534370, s ? at(s->pictures().get()) : 0, {s ? uint32_t(s->index()) : kEverything, out.at(), out.at(4)});
        x = ref<int32_t>(out.at());
        y = ref<int32_t>(out.at(4));
    }
    void remove_person(sim::Building& b, sim::Person& p) override { thiscall(0x4d29d0, at(&b), {at(&p)}); }
    void expel_person(sim::Building& b, sim::Person& p) override { thiscall(0x4d2960, at(&b), {at(&p), 0}); }
    void delete_person(sim::Person& p) override { thiscall(0x48c860, at(&game()), {at(&p)}); }
    void call_cleaner(sim::City& c, sim::Restaurant& r) override { thiscall(0x4d5360, at(&c), {at(&r)}); }
    sim::Person* create_person(sim::City& c, int kind, sim::Restaurant& r) override { return ptr<sim::Person>(thiscall(0x4d50a0, at(&c), {uint32_t(kind), at(&r)})); }
    void blow_up(sim::City& c, sim::Building& b) override { thiscall(0x4d5160, at(&c), {1, 0x2e, at(&b)}); }

    void plan_while_closed(sim::Restaurant& r) override { thiscall(0x4fe420, players(), {at(&r)}); }
    void stop_planning() override { thiscall(0x4f7020, players()); }
    void go_on_planning() override { thiscall(0x4f7080, players()); }
    void furnish_by_size(sim::Restaurant& r) override { thiscall(0x4ffcb0, players(), {at(&r), 1}); }
    void furnish(sim::Restaurant& r, int player, int style, int floor, int walls, int money) override {
        thiscall(0x4fb660, players(), {uint32_t(player), at(&r), uint32_t(style), uint32_t(floor), uint32_t(walls), uint32_t(money)});
    }
} g_ports;

template <auto Fn> void install(addr function, const char* name, std::array<uint8_t, 5> expected) {
    replace(function, name, expected, detail::Bound<Fn>::handle, detail::Bound<Fn>::bytes);
}
sim::Restaurant& restaurant_of(const Call& c) { return ref<sim::Restaurant>(c.r.ecx); }
void create(Call& c) {
    restaurant_of(c).construct(int(c.args[0]), int(c.args[1]), int(c.args[2]));
    c.r.eax = c.r.ecx;
}
void create_from_save(Call& c) {
    Stream stream(c.args[0]);
    restaurant_of(c).construct(stream, ref<sim::Company>(c.args[1]));
    c.r.eax = c.r.ecx;
}
void load(Call& c) {
    Stream stream(c.args[0]);
    restaurant_of(c).load(stream, ref<sim::Company>(c.args[1]));
}
void save(Call& c) {
    Stream stream(c.args[0]);
    restaurant_of(c).save(stream);
}
} // namespace

void connect_restaurant() { sim::set_restaurant_ports(g_ports); }
void install_restaurant() {
    install<&sim::Restaurant::account>(0x477c20, "account", {0x53, 0x55, 0x8b, 0xa9, 0xf8});
    install<&sim::Restaurant::earn>(0x477c80, "earn", {0x8b, 0x44, 0x24, 0x0c, 0x83});
    install<&sim::Restaurant::spend>(0x477e40, "spend", {0x8a, 0x44, 0x24, 0x0c, 0x83});
    install<&sim::Restaurant::sales>(0x477f50, "sales", {0x83, 0xec, 0x08, 0x8b, 0x81});
    install<&sim::Restaurant::income>(0x477fe0, "income", {0x83, 0xec, 0x08, 0x8b, 0x81});
    install<&sim::Restaurant::expenses>(0x478090, "expenses", {0x83, 0xec, 0x08, 0x8b, 0x81});
    install<&sim::Restaurant::guests>(0x47a430, "guests", {0x8b, 0x15, 0x70, 0xc6, 0x57});
    install<&sim::Restaurant::most_guests_of_a_day>(0x47a4a0, "most guests of a day", {0x8b, 0x15, 0x70, 0xc6, 0x57});
    install<&sim::Restaurant::guests_of_yesterday>(0x47a4f0, "guests of yesterday", {0x53, 0x8b, 0x5c, 0x24, 0x08});
    install<&sim::Restaurant::guests_of_today>(0x47a540, "guests of today", {0x53, 0x8b, 0x5c, 0x24, 0x08});
    install<&sim::Restaurant::most_guests_of_yesterday>(0x47a590, "most guests of yesterday", {0x53, 0x55, 0x8b, 0x6c, 0x24});
    install<&sim::Restaurant::sales_of_yesterday>(0x47a5d0, "sales of yesterday", {0xd9, 0x05, 0xe4, 0xc2, 0x55});
    install<&sim::Restaurant::best_sales_of_yesterday>(0x47a620, "best sales of yesterday", {0x51, 0x56, 0x57, 0xc7, 0x44});
    install<&sim::Restaurant::expense_group>(0x47a670, "expense group", {0x51, 0xd9, 0x05, 0xe4, 0xc2});
    install<&sim::Restaurant::highest_expense_group>(0x47a7b0, "highest expense group", {0x51, 0xa1, 0x70, 0xc6, 0x57});
    install<&sim::Restaurant::lost_guests>(0x47a820, "lost guests", {0x56, 0x8b, 0x74, 0x24, 0x08});
    install<&sim::Restaurant::statistic>(0x47a850, "statistic", {0x8b, 0x44, 0x24, 0x04, 0x83});
    install<&sim::Restaurant::highest_statistic>(0x47a8e0, "highest statistic", {0x56, 0x33, 0xc0, 0x81, 0xc1});

    install<&sim::Restaurant::temperature>(0x478140, "temperature", {0x56, 0x57, 0x8b, 0xf9, 0x6a});
    install<&sim::Restaurant::cleanliness>(0x4781b0, "cleanliness", {0x8b, 0x81, 0xf4, 0x19, 0x00});
    install<&sim::Restaurant::stock_level>(0x4781e0, "stock level", {0x53, 0x56, 0x8b, 0xb1, 0xac});
    install<&sim::Restaurant::mean_motivation>(0x478250, "mean motivation", {0x53, 0x8b, 0x99, 0x14, 0x15});
    install<&sim::Restaurant::job_load>(0x4782a0, "job load", {0xa1, 0x70, 0xc6, 0x57, 0x00});
    install<&sim::Restaurant::menu_rating>(0x478320, "menu rating", {0x56, 0x57, 0x8b, 0xf9, 0x33});
    install<&sim::Restaurant::price_rating>(0x4783c0, "price rating", {0x56, 0x57, 0x8b, 0xf9, 0x33});
    install<&sim::Restaurant::advertising_rating>(0x478420, "advertising rating", {0x56, 0x8b, 0xf1, 0x8b, 0x0d});
    install<&sim::Restaurant::rate_menu>(0x4784e0, "rate menu", {0x83, 0xec, 0x7c, 0x53, 0x55});
    install<&sim::Restaurant::staff_rating>(0x4787f0, "staff rating", {0x8b, 0x44, 0x24, 0x04, 0x56});
    install<&sim::Restaurant::rate_staff>(0x478880, "rate staff", {0x83, 0xec, 0x24, 0x53, 0x55});
    install<&sim::rate_employee>(0x478ae0, "rate employee", {0x83, 0xec, 0x14, 0x53, 0x33});
    install<&sim::Restaurant::room_rating>(0x478be0, "room rating", {0x83, 0xec, 0x08, 0x53, 0x8b});
    install<&sim::Restaurant::rate_room>(0x478db0, "rate room", {0xb8, 0x00, 0xc8, 0x00, 0x00});
    install<&sim::Restaurant::rate_style>(0x478eb0, "rate style", {0x53, 0x56, 0x8b, 0xf1, 0x57});
    install<&sim::Restaurant::rate_layout>(0x478f60, "rate layout", {0x81, 0xec, 0xe0, 0x00, 0x00});
    install<&sim::Restaurant::measure_styles>(0x479120, "measure styles", {0x83, 0xec, 0x18, 0x33, 0xc0});
    install<&sim::Restaurant::measure_uniformity>(0x4791e0, "measure uniformity", {0x83, 0xec, 0x08, 0x53, 0x56});
    install<&sim::Restaurant::measure_style_purity>(0x479290, "measure style purity", {0x83, 0xec, 0x20, 0x33, 0xc0});
    install<&sim::Restaurant::measure_fullness>(0x4793b0, "measure fullness", {0x83, 0xec, 0x0c, 0x8b, 0x44});
    install<&sim::Restaurant::is_seat>(0x479460, "is seat", {0x8b, 0x89, 0xe0, 0x14, 0x00});
    install<&sim::Restaurant::count_seats>(0x479530, "count seats", {0x83, 0xec, 0x0c, 0x8b, 0x44});
    install<&sim::Restaurant::measure_chairs>(0x4795e0, "measure chairs", {0x8b, 0x44, 0x24, 0x04, 0x56});
    install<&sim::Restaurant::measure_evenness>(0x479620, "measure evenness", {0x83, 0xec, 0x1c, 0x89, 0x4c});
    install<&sim::count_free_sides>(0x479750, "count free sides", {0x8b, 0x4c, 0x24, 0x04, 0x8b});
    install<&sim::Restaurant::measure_free_sides>(0x479960, "measure free sides", {0x83, 0xec, 0x0c, 0x8b, 0x44});
    install<&sim::Restaurant::measure_decoration>(0x479a40, "measure decoration", {0x56, 0x57, 0x8b, 0xf1, 0x6a});
    install<&sim::Restaurant::measure_extras>(0x479ab0, "measure extras", {0x56, 0x8b, 0xf1, 0x6a, 0x03});
    install<&sim::Restaurant::measure_ovens>(0x479ae0, "measure ovens", {0x56, 0x8b, 0xf1, 0x6a, 0x05});
    install<&sim::count_crowding>(0x479b00, "count crowding", {0x81, 0xec, 0x00, 0x05, 0x00});
    install<&sim::Restaurant::is_cold>(0x479c20, "is cold", {0x56, 0x8b, 0xf1, 0x8b, 0x0d});
    install<&sim::Restaurant::measure_faults>(0x479ca0, "measure faults", {0x51, 0x53, 0x56, 0x57, 0x8b});
    install<&sim::Restaurant::condition>(0x479db0, "condition", {0x81, 0xec, 0xa4, 0x00, 0x00});
    install<&sim::Restaurant::rate_comfort>(0x479ef0, "rate comfort", {0x83, 0xec, 0x40, 0x53, 0x55});
    install<&sim::Restaurant::people_bonus>(0x47a000, "people bonus", {0x81, 0xec, 0xec, 0x00, 0x00});
    install<&sim::Restaurant::rating>(0x47a3b0, "rating", {0x53, 0x55, 0x56, 0x57, 0x8b});
    install<&sim::Restaurant::count_staff>(0x47aac0, "count staff", {0x51, 0x55, 0x8b, 0xe9, 0x56});
    install<&sim::Restaurant::purchase_factor>(0x47ab20, "purchase factor", {0x51, 0x56, 0x8b, 0xf1, 0x8b});
    install<&sim::Restaurant::courtesy_bonus>(0x47aba0, "courtesy bonus", {0x56, 0x8b, 0xf1, 0x8b, 0x8e});
    install<&sim::Restaurant::speed_factor>(0x47ac10, "speed factor", {0x51, 0x56, 0x8b, 0xf1, 0x8b});
    install<&sim::Restaurant::pressure_effect>(0x47aca0, "pressure effect", {0x56, 0x8b, 0xf1, 0x8b, 0x8e});
    install<&sim::Restaurant::baking_steps>(0x47acf0, "baking steps", {0x83, 0xec, 0x10, 0x56, 0x8b});
    install<&sim::Restaurant::heaters_needed>(0x47c830, "heaters needed", {0x56, 0x57, 0x8b, 0xf9, 0x6a});
    install<&sim::Restaurant::mean_grade>(0x47c8a0, "mean grade", {0x83, 0xec, 0x34, 0x33, 0xc0});
    install<&sim::Restaurant::mean_condition>(0x47c9a0, "mean condition", {0x83, 0xec, 0x08, 0x55, 0x8b});
    install<&sim::Restaurant::mean_grade_of>(0x47ca80, "mean grade of", {0x83, 0xec, 0x0c, 0x55, 0x8b});
    install<&sim::Restaurant::mean_oven_size>(0x47cb70, "mean oven size", {0x83, 0xec, 0x0c, 0x8b, 0x81});
    install<&sim::Restaurant::count_furniture>(0x47cc10, "count furniture", {0x51, 0x56, 0x57, 0x8b, 0xf9});
    install<&sim::Restaurant::count_same>(0x47cc70, "count same", {0x55, 0x56, 0x57, 0x8b, 0xf9});
    install<&sim::Restaurant::count_group>(0x47ccd0, "count group", {0x51, 0x56, 0x57, 0x8b, 0xf9});
    install<&sim::Restaurant::furniture_at>(0x47cd30, "furniture at", {0x53, 0x55, 0x8b, 0xe9, 0x56});
    install<&sim::Restaurant::most_common>(0x47cd80, "most common", {0x83, 0xec, 0x0c, 0x53, 0x55});
    install<&sim::Restaurant::baking_rating>(0x47d910, "baking rating", {0x83, 0xec, 0x0c, 0x53, 0x55});

    install<&sim::Restaurant::is_on_shift>(0x477120, "is on shift", {0x55, 0x8b, 0xa9, 0x14, 0x15});
    install<&sim::Restaurant::remove_own_pizza>(0x477b80, "remove own pizza", {0x56, 0x8b, 0xf1, 0x8b, 0x46});
    install<&sim::Restaurant::set_own_pizza>(0x477bd0, "set own pizza", {0x8b, 0x44, 0x24, 0x04, 0x56});
    install<&sim::Restaurant::dismiss>(0x47a9d0, "dismiss", {0x51, 0x8b, 0x44, 0x24, 0x08});
    install<&sim::Restaurant::shift_of>(0x47c370, "shift of", {0x53, 0x55, 0x8b, 0x6c, 0x24});
    install<&sim::Restaurant::hire>(0x47c3e0, "hire", {0x83, 0xec, 0x0c, 0x53, 0x55});
    install<&sim::Restaurant::baking_time>(0x47d340, "baking time", {0x83, 0xec, 0x0c, 0x53, 0x55});
    install<&sim::Restaurant::count_present>(0x47e400, "count present", {0x51, 0x56, 0x57, 0x8b, 0xb9});
    install<&sim::Restaurant::is_open>(0x47e470, "is open", {0x83, 0xec, 0x08, 0x56, 0x8b});
    install<&sim::Restaurant::check_staff>(0x47ec70, "check staff", {0x53, 0x8b, 0xd9, 0x8b, 0x0d});
    install<&sim::Restaurant::check_stock>(0x47ed20, "check stock", {0x83, 0xec, 0x08, 0x53, 0x55});
    install<&sim::Restaurant::check_menu>(0x47edc0, "check menu", {0x53, 0x56, 0x8b, 0xf1, 0x57});
    install<&sim::Restaurant::menu_changed>(0x47ee50, "menu changed", {0xc7, 0x81, 0x14, 0x17, 0x00});
    install<&sim::Restaurant::check_equipment>(0x47f100, "check equipment", {0x53, 0x55, 0x56, 0x8b, 0xf1});
    install<&sim::Restaurant::check_all>(0x47fb70, "check all", {0x56, 0x8b, 0xf1, 0x83, 0x7e});
    install<&sim::Restaurant::staff_changed>(0x4805d0, "staff changed", {0x51, 0x53, 0x55, 0x8b, 0xe9});
    install<&sim::Restaurant::update_speeds>(0x480690, "update speeds", {0x55, 0x8b, 0xec, 0x83, 0xe4});
    install<&sim::Restaurant::add_pressure>(0x480740, "add pressure", {0x8b, 0x81, 0xd4, 0x14, 0x00});
    install<&sim::Restaurant::motivation_loss>(0x480760, "motivation loss", {0x83, 0xec, 0x08, 0x8b, 0x81});

    install<&sim::Restaurant::drop_litter>(0x477190, "drop litter", {0x64, 0xa1, 0x00, 0x00, 0x00});
    install<&sim::Restaurant::remove_furniture>(0x47c5b0, "remove furniture", {0x8b, 0x44, 0x24, 0x04, 0x56});
    install<&sim::Restaurant::clear_room>(0x47c5e0, "clear room", {0x83, 0xec, 0x08, 0x55, 0x56});
    install<&sim::Restaurant::remove_all_litter>(0x47c730, "remove all litter", {0x57, 0x8b, 0xf9, 0xe8, 0x18});
    install<&sim::Restaurant::start_furnishing>(0x47c7b0, "start furnishing", {0x8b, 0x44, 0x24, 0x04, 0x89});
    install<&sim::Restaurant::finish_furnishing>(0x47c7d0, "finish furnishing", {0x56, 0x8b, 0xf1, 0xd9, 0x86});
    install<&sim::Restaurant::stands_at_table>(0x47ce50, "stands at table", {0x53, 0x55, 0x56, 0x57, 0x8b});
    install<&sim::Restaurant::count_usable_chairs>(0x47d010, "count usable chairs", {0x51, 0x53, 0x8b, 0xd9, 0x57});
    install<&sim::Restaurant::find_free_chair>(0x47d080, "find free chair", {0x81, 0xec, 0xd4, 0x07, 0x00});
    install<&sim::Restaurant::furniture_of>(0x47d270, "furniture of", {0x6a, 0xff, 0x68, 0xab, 0x7f});
    install<&sim::Restaurant::add_furniture>(0x47e0e0, "add furniture", {0x56, 0x57, 0x8b, 0x7c, 0x24});
    install<&sim::Restaurant::furniture_at>(0x47e130, "furniture at", {0x53, 0x8b, 0xd9, 0x55, 0x56});
    install<&sim::Restaurant::furniture_on>(0x47e180, "furniture on", {0x53, 0x8b, 0xd9, 0x55, 0x56});
    install<&sim::Restaurant::litter_on>(0x47e1d0, "litter on", {0x53, 0x55, 0x56, 0x57, 0x8b});
    install<&sim::Restaurant::wear_out>(0x47f180, "wear out", {0x83, 0xec, 0x14, 0x53, 0x33});
    install<&sim::Restaurant::repair_by_manager>(0x47f210, "repair by manager", {0x51, 0x8b, 0x81, 0xc4, 0x14});
    install<&sim::Restaurant::repair_price>(0x47f230, "repair price", {0x8b, 0x41, 0x30, 0x8b, 0x0d});
    install<&sim::Restaurant::repair_all>(0x47f2e0, "repair all", {0x83, 0xec, 0x08, 0x53, 0x55});
    install<&sim::Restaurant::remove_litter>(0x4803c0, "remove litter", {0x83, 0xec, 0x14, 0x56, 0x57});
    install<&sim::Restaurant::nearest_litter>(0x480460, "nearest litter", {0x81, 0xec, 0x2c, 0x03, 0x00});
    install<&sim::Restaurant::repair>(0x480a70, "repair", {0x56, 0x57, 0x8b, 0x7c, 0x24});
    install<&sim::Restaurant::sell>(0x480ab0, "sell", {0x53, 0x8b, 0x5c, 0x24, 0x08});
    install<&sim::Restaurant::owns>(0x480bf0, "owns", {0x53, 0x8b, 0xd9, 0x55, 0x56});
    install<&sim::Restaurant::sell_and_rejoin>(0x481050, "sell and rejoin", {0x53, 0x8b, 0x5c, 0x24, 0x08});

    install<&sim::Restaurant::bake>(0x47d4a0, "bake", {0x55, 0x8b, 0xec, 0x83, 0xe4});
    install<&sim::Restaurant::create_stocks>(0x47e6e0, "create stocks", {0x81, 0xec, 0x80, 0x02, 0x00});
    install<&sim::Restaurant::choose_empty_stock>(0x47e750, "choose empty stock", {0x81, 0xec, 0xa8, 0x01, 0x00});
    install<&sim::Restaurant::beside_stock>(0x47e860, "beside stock", {0x56, 0x8b, 0x74, 0x24, 0x08});
    install<&sim::Restaurant::clear_stock>(0x47e8c0, "clear stock", {0x56, 0x57, 0x8b, 0x7c, 0x24});
    install<&sim::Restaurant::deliver>(0x47e930, "deliver", {0x6a, 0xff, 0x68, 0x7b, 0x80});
    install<&sim::Restaurant::stocks_changed>(0x47ea30, "stocks changed", {0x53, 0x8b, 0xd9, 0x55, 0x57});
    install<&sim::Restaurant::remove_stock>(0x47eab0, "remove stock", {0x53, 0x55, 0x8b, 0x6c, 0x24});
    install<&sim::Restaurant::throw_away>(0x47eb30, "throw away", {0x8b, 0x44, 0x24, 0x04, 0x56});
    install<&sim::Restaurant::add_served>(0x47eba0, "add served", {0x8b, 0x44, 0x24, 0x04, 0x81});
    install<&sim::Restaurant::order_of>(0x47ebc0, "order of", {0x53, 0x55, 0x8b, 0xa9, 0xd8});
    install<&sim::Restaurant::remove_served>(0x47ec00, "remove served", {0x8b, 0x44, 0x24, 0x04, 0x56});
    install<&sim::Restaurant::mean_freshness>(0x47ee60, "mean freshness", {0x51, 0x53, 0x55, 0x8b, 0xa9});
    install<&sim::Restaurant::throw_away_stale>(0x47eed0, "throw away stale", {0x56, 0x57, 0x8b, 0xf9, 0x33});
    install<&sim::Restaurant::stock>(0x47f400, "stock", {0x8b, 0x44, 0x24, 0x04, 0x6a});
    install<&sim::Restaurant::remove_all_stocks>(0x47fd20, "remove all stocks", {0x56, 0x8b, 0xf1, 0x8b, 0x86});
    install<&sim::Restaurant::ingredient_factor>(0x47fd90, "ingredient factor", {0x55, 0x56, 0x8b, 0xf1, 0x33});
    install<&sim::Restaurant::choose_full_stock>(0x480c40, "choose full stock", {0x6a, 0xff, 0x68, 0xd8, 0x80});

    install<&sim::Restaurant::pass_hour>(0x4773a0, "pass hour", {0x83, 0xec, 0x0c, 0x55, 0x8b});
    install<&sim::Restaurant::pass_day>(0x477850, "pass day", {0x6a, 0xff, 0x68, 0x2b, 0x7f});
    install<&sim::Restaurant::close_books>(0x47a920, "close books", {0x56, 0x8b, 0xf1, 0x8b, 0x0d});
    install<&sim::Restaurant::copy_reports>(0x47c3c0, "copy reports", {0x56, 0x57, 0x8b, 0x7c, 0x24});
    install<&sim::Restaurant::forget_reports>(0x47c590, "forget reports", {0x8d, 0x81, 0x4e, 0x15, 0x00});
    install<&sim::Restaurant::count_guest>(0x47db10, "count guest", {0x8b, 0x44, 0x24, 0x08, 0x8b});
    install<&sim::Restaurant::pass_slot>(0x47ef30, "pass slot", {0x51, 0x53, 0x55, 0x8b, 0xe9});
    install<&sim::Restaurant::update_stars>(0x47fbd0, "update stars", {0x51, 0x53, 0x55, 0x56, 0x8b});
    install<&sim::Restaurant::guest_came>(0x47fd50, "guest came", {0x8b, 0x44, 0x24, 0x04, 0x66});
    install<&sim::Restaurant::hygiene_problem>(0x47ff10, "hygiene problem", {0x53, 0x8b, 0xd9, 0x56, 0x57});
    install<&sim::Restaurant::staff_problem>(0x47ffb0, "staff problem", {0x53, 0x55, 0x56, 0x57, 0x8b});
    install<&sim::Restaurant::crime_problem>(0x480010, "crime problem", {0xa1, 0x70, 0xc6, 0x57, 0x00});
    install<&sim::Restaurant::is_warm_enough>(0x480b40, "is warm enough", {0x83, 0xec, 0x20, 0xb8, 0x14});
    install<&sim::Restaurant::add_victim>(0x480fb0, "add victim", {0x56, 0x8b, 0xf1, 0x8b, 0x86});

    install<&sim::Restaurant::cleaner>(0x477360, "cleaner", {0x56, 0x57, 0x8b, 0xf9, 0x33});
    install<&sim::Restaurant::nearest_eater>(0x47d150, "nearest eater", {0x83, 0xec, 0x08, 0x56, 0x8b});
    install<&sim::Restaurant::add_order>(0x47d210, "add order", {0x8b, 0x44, 0x24, 0x04, 0x81});
    install<&sim::Restaurant::add_meal>(0x47d230, "add meal", {0x8b, 0x44, 0x24, 0x04, 0x81});
    install<&sim::Restaurant::add_replacement>(0x47d250, "add replacement", {0x8b, 0x44, 0x24, 0x04, 0x81});
    install<&sim::Restaurant::request_change>(0x47f420, "request change", {0x8b, 0x44, 0x24, 0x04, 0x55});
    install<&sim::Restaurant::do_pending_change>(0x47f470, "do pending change", {0x53, 0x56, 0x8b, 0xf1, 0x57});
    install<&sim::Restaurant::expel>(0x47f5c0, "expel", {0x8b, 0x89, 0xf0, 0x16, 0x00});
    install<&sim::Restaurant::expel_intruders>(0x47f5f0, "expel intruders", {0x55, 0x8b, 0xe9, 0x56, 0x57});
    install<&sim::Restaurant::expel_killers>(0x47f670, "expel killers", {0x51, 0xa1, 0x70, 0xc6, 0x57});
    install<&sim::Restaurant::wait_for_empty_room>(0x47fa40, "wait for empty room", {0x55, 0x56, 0x57, 0x8b, 0xf9});
    install<&sim::Restaurant::finish_rebuilding>(0x47fb40, "finish rebuilding", {0x56, 0x8b, 0xf1, 0x8b, 0x0d});
    install<&sim::Restaurant::belongs_to_user>(0x47fd70, "belongs to user", {0x56, 0x8b, 0xf1, 0x8b, 0x0d});
    install<&sim::Restaurant::switch_off>(0x47fe10, "switch off", {0x8b, 0x44, 0x24, 0x04, 0x53});
    install<&sim::Restaurant::switch_on>(0x47fe70, "switch on", {0x8b, 0x44, 0x24, 0x04, 0x53});
    install<&sim::Restaurant::count_vermin>(0x47fed0, "count vermin", {0x56, 0x8b, 0xb1, 0xf0, 0x16});
    install<&sim::Restaurant::count_guards>(0x480060, "count guards", {0x8b, 0x89, 0xf0, 0x16, 0x00});
    install<&sim::Restaurant::count_litter>(0x480050, "count litter", {0x8b, 0x81, 0xf4, 0x19, 0x00});
    install<&sim::Restaurant::count_harmless_gangsters>(0x480070, "count harmless gangsters", {0x53, 0x56, 0x57, 0x8b, 0xf9});
    install<&sim::Restaurant::count_police>(0x4800c0, "count police", {0x8b, 0x89, 0xf0, 0x16, 0x00});
    install<&sim::Restaurant::count_gangsters>(0x4800d0, "count gangsters", {0x53, 0x56, 0x57, 0x8b, 0xf9});
    install<&sim::Restaurant::count_enemies>(0x480130, "count enemies", {0x53, 0x8b, 0xd9, 0x55, 0x56});
    install<&sim::Restaurant::frighten_guests>(0x480200, "frighten guests", {0x83, 0xec, 0x08, 0x53, 0x55});
    install<&sim::Restaurant::is_locked>(0x480880, "is locked", {0x8b, 0x81, 0xf0, 0x16, 0x00});
    install<&sim::Restaurant::set_locked>(0x4808a0, "set locked", {0x8b, 0x81, 0xf0, 0x16, 0x00});
    install<&sim::Restaurant::furnish_as>(0x4808c0, "furnish as", {0x8b, 0x44, 0x24, 0x04, 0x8b});
    install<&sim::Restaurant::breed_vermin>(0x480900, "breed vermin", {0x6a, 0xff, 0x68, 0xb8, 0x80});
    install<&sim::Restaurant::count_armed>(0x480ba0, "count armed", {0x53, 0x56, 0x8b, 0xb1, 0xf0});
    install<&sim::Restaurant::is_seat_taken>(0x480d20, "is seat taken", {0x53, 0x55, 0x56, 0x57, 0x8b});
    install<&sim::Restaurant::lose_chair>(0x480d80, "lose chair", {0x53, 0x55, 0x57, 0x8b, 0xf9});
    install<&sim::Restaurant::update_company_sign>(0x480e30, "update company sign", {0x56, 0x57, 0x8b, 0xb9, 0xf0});
    install<&sim::Restaurant::nearest_vermin>(0x480e80, "nearest vermin", {0x83, 0xec, 0x14, 0x8b, 0x44});
    install<&sim::Restaurant::rename>(0x481010, "rename", {0x53, 0x56, 0x8b, 0xd1, 0x57});
    install<&sim::Restaurant::set_pending_change>(0x4810a0, "set pending change", {0x8b, 0x44, 0x24, 0x04, 0x85});
    install<&sim::Restaurant::forget_rivals>(0x4810e0, "forget rivals", {0x57, 0x8b, 0xf9, 0x8b, 0x87});
    install<&sim::Restaurant::count_rivals>(0x481140, "count rivals", {0x56, 0x8b, 0xf1, 0x8b, 0x86});

    replace(0x476b60, "create restaurant", {0x6a, 0xff, 0x68, 0x5a, 0x7e}, create, 12);
    replace(0x477000, "create restaurant from a save", {0x6a, 0xff, 0x68, 0xee, 0x7e}, create_from_save, 8);
    replace(0x47b000, "load restaurant", {0x64, 0xa1, 0x00, 0x00, 0x00}, load, 8);
    replace(0x47b9e0, "save restaurant", {0x83, 0xec, 0x14, 0x53, 0x55}, save, 4);
    install<&sim::Restaurant::destroy_and_release>(0x476fe0, "destroy and release", {0x56, 0x8b, 0xf1, 0xe8, 0x38});
    install<&sim::Restaurant::choose_name>(0x477aa0, "choose name", {0x83, 0xec, 0x0c, 0x53, 0x55});
    install<&sim::Restaurant::move_into>(0x47c2b0, "move into", {0x64, 0xa1, 0x00, 0x00, 0x00});
    install<&sim::Restaurant::destroy>(0x47e220, "destroy", {0x6a, 0xff, 0x68, 0x5e, 0x80});
    install<&sim::Restaurant::show_flooring>(0x47e5e0, "show flooring", {0x81, 0xec, 0xa0, 0x00, 0x00});
    install<&sim::Restaurant::show_walls>(0x47e6a0, "show walls", {0x56, 0x8b, 0xf1, 0x57, 0x8b});
    install<&sim::Restaurant::enlarge>(0x47f780, "enlarge", {0x6a, 0xff, 0x68, 0xa6, 0x80});
    install<&sim::release_all>(0x47ec30, "release all", {0x53, 0x56, 0x57, 0x8b, 0x7c});

    install<&sim::Restaurant::pick_people>(0x47db30, "pick people", {0x83, 0xec, 0x24, 0xa1, 0x70});
    install<&sim::Restaurant::pick_furniture>(0x47dd00, "pick furniture", {0x83, 0xec, 0x34, 0x56, 0x8b});
    install<&sim::Restaurant::pick>(0x47de40, "pick", {0x6a, 0xff, 0x68, 0xcb, 0x7f});
}
} // namespace pc2::port
