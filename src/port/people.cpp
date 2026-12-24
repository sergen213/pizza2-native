#include "game/internal.h"
#include "port/internal.h"
#include "port/port.h"
#include "runtime/internal.h"
#include "sim/duties.h"
#include "sim/fights.h"
#include "sim/meals.h"
#include "sim/people_ports.h"
#include "sim/visits.h"

namespace pc2::port {
using namespace guest;
namespace {
using namespace sim;
constexpr addr kIso = 0x57c5cc, kSound = 0x57ba0c, kNames = 0x57ba10, kScreen = 0x58072c;

addr at(const void* p) { return to_guest(p); }
template <class T> T* object(uint32_t a) { return ptr<T>(a); }
uint32_t bits(float f) { return std::bit_cast<uint32_t>(f); }
// Functions that return a floating point number leave it in the x87's first register, which the way back does not touch.
double x87_result() {
    double d;
    asm volatile("fstpl %0" : "=m"(d) : : "st");
    return d;
}
// Room for results that original functions write through pointers. The far end of the thread's stack is never in use.
template <class T, size_t N = 1> class Out {
public:
    Out() : at_(current()->stack_base + used_) { used_ += kBytes; }
    ~Out() { used_ -= kBytes; }
    Out(const Out&) = delete;
    addr operator[](uint32_t i) const { return at_ + i * uint32_t(sizeof(T)); }
    T& value(uint32_t i = 0) const { return ref<T>((*this)[i]); }
private:
    static constexpr uint32_t kBytes = uint32_t(sizeof(T) * N + 15) & ~15u;
    static inline thread_local uint32_t used_ = 0;
    addr at_;
};

struct Ports final : PeoplePorts {
    Game& game() override { return ref<Game>(ref<addr>(game::kGame)); }
    uint32_t game_ms() override { return uint32_t(game::game_time_ns() / 1'000'000); }
    addr g() { return ref<addr>(game::kGame); }
    addr rivals() { return ref<addr>(g() + 0x90); }
    addr tasks() { return ref<addr>(at(game().player(0).get()) + 0xa8); }
    addr goals() { return at(game().player(0)->goals().get()); }

    void create_sprite(Person& p, bool inside, int32_t profession) override { thiscall(0x504e90, at(&p), {inside, ~0u, uint32_t(profession)}); }
    bool take_off_map(Map& m, Sprite& s) override { return thiscall(0x4f13d0, at(&m), {at(&s)}); }
    void free_animation(AnimationSet& s, int32_t i) override { thiscall(0x533a50, at(&s), {uint32_t(i)}); }
    AnimationSet& bubbles() override { return ref<AnimationSet>(ref<addr>(ref<addr>(kIso) + 0x2c3b4)); }
    bool finish_pending_motion(Map& m, Sprite& s) override { return thiscall(0x4f1b60, at(&m), {at(&s)}); }
    void set_position(AnimationSet& s, int32_t i, Point p) override { thiscall(0x5342e0, at(&s), {uint32_t(i), uint32_t(p.x), uint32_t(p.y)}); }
    void start_animation(AnimationSet& s, int32_t i, int32_t motion) override { thiscall(0x533aa0, at(&s), {uint32_t(i), uint32_t(motion)}); }
    void start_animation_segment(AnimationSet& s, int32_t i, int32_t segment, bool only) override { thiscall(0x533af0, at(&s), {uint32_t(i), uint32_t(segment), only}); }
    void stop_animation(AnimationSet& s, int32_t i) override { thiscall(0x533a70, at(&s), {uint32_t(i)}); }
    void restart_animation_clock(AnimationSet& s, int32_t i) override { thiscall(0x533c60, at(&s), {uint32_t(i)}); }
    void set_animation_speed(AnimationSet& s, int32_t i, double speed) override {
        const uint64_t v = std::bit_cast<uint64_t>(speed);
        thiscall(0x534c30, at(&s), {uint32_t(i), uint32_t(v), uint32_t(v >> 32)});
    }
    void redraw(const Sprite::Rect& r) override { thiscall(0x534e20, ref<addr>(kScreen), {at(&r)}); }
    void redraw_table(Map& m, Tile& t) override { thiscall(0x4f5bb0, at(&m), {at(&t)}); }
    bool start_way(Map& m, Sprite& s, Node* from, Node* to) override { return thiscall(0x4f1ab0, at(&m), {1, at(&s), at(from), at(to)}); }
    void advance(Map& m, Sprite& s, uint32_t now) override { thiscall(0x4f21e0, at(&m), {at(&s), now}); }
    bool find_way(Map& m, Node* from, Node* to, Sprite& found) override { return thiscall(0x4f1750, at(&m), {at(from), at(to), at(&found), 1}); }
    bool is_reachable(Map& m, Node* from, Node* to) override {
        const Out<uint8_t, 0x310> way;
        return thiscall(0x4f14a0, at(&m), {at(from), at(to), way[0]});
    }
    void append_to_path(Sprite& s, Node* n) override { thiscall(0x54b3d0, at(&s.path()), {at(n)}); }
    void create_path(Sprite& s) override { thiscall(0x54b390, at(&s.path())); }
    void destroy_path(Sprite& s) override { thiscall(0x535e10, at(&s.path())); }
    Node* random_neighbour(Map& m, Node* n, Node* not_back_to) override { return object<Node>(thiscall(0x4f12c0, at(&m), {1, at(n), at(not_back_to)})); }
    Node* random_tile(Map& m, bool staff_areas) override { return object<Node>(thiscall(0x4f50d0, at(&m), {0, staff_areas, staff_areas})); }
    Node* random_spot(Map& m, Spot s) override { return object<Node>(thiscall(0x4f4f20, at(&m), {uint32_t(s)})); }
    Node* random_store_tile(Map& m) override { return object<Node>(thiscall(0x4f5260, at(&m))); }
    Node* entrance(Map& m) override { return object<Node>(thiscall(0x4f3a90, at(&m))); }
    Node* exit(Map& m) override { return object<Node>(thiscall(0x4f3ad0, at(&m))); }
    Tile* neighbour(Map& m, Tile& t, int direction) override { return object<Tile>(thiscall(0x4f3e10, at(&m), {at(&t), uint32_t(direction)})); }
    Tile* tile_at(Map& m, int32_t x, int32_t y) override { return object<Tile>(thiscall(0x4ef4b0, at(&m), {uint32_t(x), uint32_t(y)})); }
    Tile* tile_under(Map& m, Point p) override { return object<Tile>(thiscall(0x4ed5a0, at(&m), {uint32_t(p.x), uint32_t(p.y), 1, 0})); }
    Tile* table_of_seat(Map& m, Sprite& s, int32_t seat) override { return object<Tile>(thiscall(0x4ee640, at(&m), {at(&s), uint32_t(seat)})); }
    Point centre(Map& m, Tile& t) override {
        const Out<int32_t, 2> out;
        thiscall(0x4f34c0, at(&m), {at(&t), out[0], out[1]});
        return {out.value(0), out.value(1)};
    }
    int distance(Map& m, Node& a, Node& b) override { return int(thiscall(0x4ed500, at(&m), {at(&a), at(&b)})); }
    void block_tiles(Map& m, List& tiles, bool blocked) override { thiscall(0x4f2fc0, at(&m), {blocked, at(&tiles)}); }
    void mark_walkable_nodes(Map& m) override { thiscall(0x4f4ed0, at(&m)); }
    void unmark_nodes(Map& m) override { thiscall(0x4edb70, at(&m), {1}); }
    Stand random_furniture_to_destroy(Map& m, Person& p, Restaurant& r) override {
        const Out<int32_t, 2> out;
        Node* const n = object<Node>(thiscall(0x4f5310, at(&m), {at(&p), at(&r), out[0], out[1]}));
        return {n, out.value(0), out.value(1)};
    }
    int32_t* work_place(Map& m, Restaurant& r) override { return object<int32_t>(thiscall(0x4f3ce0, at(&m), {at(&r)})); }

    Node* arrival_node(Building& b) override { return object<Node>(thiscall(0x4d22c0, at(&b))); }
    void enter_list(Building& b, Person& p) override { thiscall(0x4d28f0, at(&b), {at(&p)}); }
    void leave_list(Building& b, Person& p, bool stays) override { thiscall(0x4d2960, at(&b), {at(&p), stays}); }
    int count_inside(Building& b, Role r) override { return int(thiscall(0x4d2ae0, at(&b), {uint32_t(r)})); }
    void show_phone(Building& b, Map& m) override { thiscall(0x4d2d10, at(&b), {at(&m), 1}); }
    void hide_phone(Building& b, Map& m) override { thiscall(0x4d2d80, at(&b), {at(&m), 1}); }
    void show_phone_progress(Building& b, Map& m, int step) override { thiscall(0x4d2fa0, at(&b), {at(&m), uint32_t(step)}); }
    Building* random_building(City& c, BuildingType t) override { return object<Building>(thiscall(0x4d74c0, at(&c), {uint32_t(t), 0, 0})); }
    int count_buildings(City& c, BuildingType t) override { return int(thiscall(0x4d8780, at(&c), {uint32_t(t)})); }
    List* pizzerias_near(City& c, int group, Point p) override { return object<List>(thiscall(0x4d7ed0, at(&c), {uint32_t(group), uint32_t(p.x), uint32_t(p.y)})); }
    List* phoning_buildings(City& c) override { return object<List>(thiscall(0x4d5ab0, at(&c))); }
    void delete_list(List* l) override { thiscall(ref<addr>(l->vtable), at(l), {1}); }
    Building* favourite(Person& p, List& l) override { return object<Building>(thiscall(0x4d82b0, at(&l), {at(&p), at(&l)})); }
    Building* nearest_department_store(City& c, Building& from) override { return object<Building>(thiscall(0x4d8be0, at(&c), {at(&from)})); }
    Person& create_object(City& c, Role what, Restaurant& r) override { return ref<Person>(thiscall(0x4d50a0, at(&c), {uint32_t(what), at(&r)})); }
    Person& create_guest(City& c, int group, int sex) override { return ref<Person>(thiscall(0x4d8c80, at(&c), {1, uint32_t(group), uint32_t(sex)})); }
    void create_explosion(City& c, Blast what, Building& b) override { thiscall(0x4d5160, at(&c), {uint32_t(what), uint32_t(Role::Explosion), at(&b)}); }
    void make_ruin(City& c, Building& b) override { thiscall(0x4d77b0, at(&c), {at(&b), 7, ~0u, 0x23, ~0u}); }
    void end_raid(City& c, RaidResult r, int number) override { thiscall(0x4dc330, at(&c), {uint32_t(r), uint32_t(number)}); }
    void alarm_police(City& c, Restaurant& r) override { thiscall(0x4d9de0, at(&c), {at(&r)}); }
    void hold_inspection(City& c, int office, Restaurant& r, Condition condition, int bribed_by) override {
        thiscall(0x4d9a10, at(&c), {uint32_t(office), at(&r), uint32_t(condition), uint32_t(bribed_by)});
    }

    bool is_open_in(Restaurant& r, int minutes) override { return thiscall(0x47e470, at(&r), {uint32_t(minutes)}); }
    bool is_ruined(Restaurant& r) override { return thiscall(0x480880, at(&r)); }
    bool is_warm_enough_for(Restaurant& r, int group) override { return thiscall(0x480b40, at(&r), {uint32_t(group)}); }
    void count_arrival(Restaurant& r, int group) override { thiscall(0x47fd50, at(&r), {uint32_t(group)}); }
    void count_order(Restaurant& r, int group, int sex) override { thiscall(0x47db10, at(&r), {uint32_t(group), uint32_t(sex)}); }
    int attraction(Restaurant& r, int group) override { return int(thiscall(0x47a3b0, at(&r), {uint32_t(group), 0})); }
    int service(Restaurant& r, int group) override { return int(thiscall(0x4787f0, at(&r), {uint32_t(group)})); }
    int ambience(Restaurant& r, int group) override { return int(thiscall(0x478be0, at(&r), {uint32_t(group)})); }
    int food(Restaurant& r, int group) override { return int(thiscall(0x478320, at(&r), {uint32_t(group)})); }
    int adjustment(Restaurant& r, int group) override { return int(thiscall(0x47a000, at(&r), {uint32_t(group)})); }
    void rate_music(Restaurant& r, int group, bool only_music) override { thiscall(0x479ef0, at(&r), {uint32_t(group), only_music}); }
    bool is_cold(Restaurant& r) override { return thiscall(0x479c20, at(&r)); }
    double staff_factor(Restaurant& r) override { thiscall(0x47ac10, at(&r)); return x87_result(); }
    int cooking_time(Restaurant& r, Employee& e, int amount) override { return int(thiscall(0x47d340, at(&r), {at(&e), uint32_t(amount)})); }
    void take_money(Restaurant& r, int booking, float amount) override { thiscall(0x477c80, at(&r), {uint32_t(booking), bits(amount), ~0u}); }
    Furniture* reserve_chair(Restaurant& r, Person& p, int32_t& found) override {
        const Out<int32_t> out;
        Furniture* const f = object<Furniture>(thiscall(0x47d080, at(&r), {at(&p), 1, out[0]}));
        found = out.value();
        return f;
    }
    Furniture* furniture_on(Restaurant& r, int32_t x, int32_t y) override { return object<Furniture>(thiscall(0x47cd30, at(&r), {uint32_t(x), uint32_t(y)})); }
    Furniture* furniture_on(Restaurant& r, int32_t tile) override { return object<Furniture>(thiscall(0x47e180, at(&r), {uint32_t(tile)})); }
    int chair_direction(int32_t thing, Furniture& f) override { return int(thiscall(0x489b20, g(), {uint32_t(thing), uint32_t(f.type()), uint32_t(f.facing())})); }
    bool is_seat(Furniture& f) override { return uint8_t(thiscall(0x4e5df0, at(&f))) == 1; }
    void damage(Furniture& f, uint8_t condition) override { thiscall(0x4e6300, at(&f), {condition}); }
    void chase_guests_from(Restaurant& r, Furniture& f) override { thiscall(0x480d80, at(&r), {at(&f)}); }
    void remove_furniture(Restaurant& r, Furniture& f) override { thiscall(0x4e6170, at(&f), {at(&r)}); }
    Person* waiting_guest(Restaurant& r, Person& waiter) override { return object<Person>(thiscall(0x47d150, at(&r), {at(&waiter)})); }
    void order_to_cook(Restaurant& r, Person& p) override { thiscall(0x47d210, at(&r), {at(&p)}); }
    void order_to_serve(Restaurant& r, Person& p) override { thiscall(0x47d230, at(&r), {at(&p)}); }
    void order_to_deliver(Restaurant& r, Person& p) override { thiscall(0x47d250, at(&r), {at(&p)}); }
    Order* sale_to(Restaurant& r, int32_t id) override { return object<Order>(thiscall(0x47ebc0, at(&r), {uint32_t(id)})); }
    void forget_sale(Restaurant& r, Person& p) override { thiscall(0x47ec00, at(&r), {at(&p)}); }
    void add_sale(Restaurant& r, Order& o) override { thiscall(0x47eba0, at(&r), {at(&o)}); }
    int sell(Restaurant& r, Order& o) override { return int(thiscall(0x47d4a0, at(&r), {at(&o), 1})); }
    int empty_stock_place(Restaurant& r) override { return int(thiscall(0x47e750, at(&r))); }
    int random_full_stock(Restaurant& r) override { return int(thiscall(0x480c40, at(&r))); }
    Node* node_before(Restaurant& r, Stock& s) override { return object<Node>(thiscall(0x47e860, at(&r), {at(&s)})); }
    void unpack(Restaurant& r, int32_t place) override { thiscall(0x47e930, at(&r), {uint32_t(place)}); }
    void confiscate(Restaurant& r, int32_t place) override { thiscall(0x47eb30, at(&r), {uint32_t(place)}); }
    int stock_level(Restaurant& r) override { return int(thiscall(0x4781e0, at(&r))); }
    Node* next_dirt(Restaurant& r, Node* from, int32_t& tile, int32_t& direction) override {
        const Out<int32_t, 2> out;
        out.value(0) = tile; out.value(1) = direction;
        Node* const n = object<Node>(thiscall(0x480460, at(&r), {at(from), out[0], out[1]}));
        tile = out.value(0); direction = out.value(1);
        return n;
    }
    Object* dirt_on(Restaurant& r, int32_t tile) override { return object<Object>(thiscall(0x47e1d0, at(&r), {uint32_t(tile)})); }
    void remove_dirt(Restaurant& r, Object& dirt) override { thiscall(0x4803c0, at(&r), {at(&dirt)}); }
    int count_vermin(Restaurant& r) override { return int(thiscall(0x47fed0, at(&r))); }
    Person* nearest_vermin(Restaurant& r, Person& p) override { return object<Person>(thiscall(0x480e80, at(&r), {at(&p)})); }
    void exterminator_came(Restaurant& r) override { thiscall(0x47fe10, at(&r), {1}); }
    void exterminator_left(Restaurant& r) override { thiscall(0x47fe70, at(&r), {1}); }
    void send_all_out(Restaurant& r, int reason) override { thiscall(0x47f420, at(&r), {uint32_t(reason)}); }
    void frighten_guests(Restaurant& r, Bubble b) override { thiscall(0x480200, at(&r), {uint32_t(b)}); }
    void stink_bomb_went_off(Restaurant& r) override { thiscall(0x480fb0, at(&r)); }
    bool award_star(Restaurant& r) override { return uint8_t(thiscall(0x47fbd0, at(&r))); }
    int count_suspects(Restaurant& r, Job j) override { return int(thiscall(0x480130, at(&r), {uint32_t(j)})); }
    int count_guards(Restaurant& r) override { return int(thiscall(0x480060, at(&r))); }
    int count_waiting_gangsters(Restaurant& r) override { return int(thiscall(0x480070, at(&r))); }
    int count_policemen(Restaurant& r) override { return int(thiscall(0x4800c0, at(&r))); }
    int count_attackers(Restaurant& r) override { return int(thiscall(0x4800d0, at(&r))); }
    int leaving_costs(Restaurant& r, Role role) override { return int(thiscall(0x480760, at(&r), {uint32_t(role)})); }

    float price(Recipe& recipe, Restaurant& r) override { thiscall(0x513bf0, at(&recipe), {at(&r), uint32_t(-999)}); return float(x87_result()); }
    int recipe_liking(Recipe& recipe, Restaurant& r, float price, int group) override { return int(thiscall(0x5139e0, at(&recipe), {at(&r), bits(price), uint32_t(group)})); }
    int recipe_quality(Recipe& recipe, Restaurant& r, int group) override { return int(thiscall(0x47d910, at(&r), {at(&recipe), uint32_t(group)})); }
    int taste(Recipe& recipe, int group) override { return int(thiscall(0x513980, at(&recipe), {uint32_t(group)})); }
    int recipes_offered(Company& c) override { return int(thiscall(0x4ddde0, at(&c))); }
    Recipe* offered_recipe(Company& c, int number) override { return object<Recipe>(thiscall(0x4dde30, at(&c), {uint32_t(number)})); }
    Liking ingredient_liking(City& c, int group, Ingredient& i) override {
        const Out<int32_t, 2> out;
        thiscall(0x4d7640, at(&c), {0, uint32_t(group), at(&i), out[0], out[1]});
        return {out.value(0), out.value(1)};
    }
    int group_opinion(City& c, int group, Ingredient& i) override { return int(thiscall(0x4dbfc0, at(&c), {uint32_t(group), i.kind()})); }

    int speed(Employee& e) override { return int(thiscall(0x4d3fc0, at(&e))); }
    int fitness(Employee& e) override { return int(thiscall(0x4d3fe0, at(&e))); }
    int ability(Employee& e) override { return int(thiscall(0x4d4000, at(&e))); }
    void set_motivation(Employee& e, int v) override { thiscall(0x4d4120, at(&e), {uint32_t(v)}); }
    void set_fitness(Employee& e, int v) override { thiscall(0x4d4150, at(&e), {uint32_t(v)}); }
    bool is_on_leave(Employee& e) override { return uint8_t(thiscall(0x4d4310, at(&e))); }
    bool is_ill(Employee& e) override { return uint8_t(thiscall(0x4d42c0, at(&e))); }
    bool is_in_training(Employee& e) override { return uint8_t(thiscall(0x4d42e0, at(&e))); }
    int gangster_limit(Company& c, Role r) override { return int(thiscall(0x4e3730, at(&c), {uint32_t(r)})); }
    int count_gangsters(Company& c, Role r) override { return int(thiscall(0x4e1d40, at(&c), {uint32_t(r)})); }
    void enlist(Company& c, int32_t id, Role r) override { thiscall(0x4e2080, at(&c), {uint32_t(id), uint32_t(r)}); }
    void dismiss(Company& c, int32_t id) override { thiscall(0x4e2110, at(&c), {uint32_t(id)}); }
    void strike_off(Company& c, int32_t id) override { thiscall(0x4e21d0, at(&c), {uint32_t(id)}); }
    int weapon_value(Company& c, Role r, int what) override { return int(thiscall(0x4e25b0, at(&c), {uint32_t(r), uint32_t(what)})); }
    void clear_grudge(Company& c, int against, int own) override { thiscall(0x4e3d80, at(&c), {uint32_t(against), uint32_t(own), 0}); }
    int count_people(Job j, Role r, Building* b, int company) override { return int(thiscall(0x48a090, g(), {uint32_t(j), uint32_t(r), at(b), uint32_t(company)})); }
    void call_off_attacks(Building& b, bool all, Person& except) override { thiscall(0x48c220, g(), {at(&b), all, at(&except)}); }
    void add_person(Person& p) override { thiscall(0x482790, g(), {at(&p)}); }
    Person& create_gangster(Role r, int32_t city) override {
        constexpr uint32_t kPersonBytes = 0x16c;
        const addr p = thiscall(0x504610, call(0x54e221, {kPersonBytes}), {uint32_t(r), uint32_t(city), 0, 0, ~0u});
        const addr title = r == Role::Thug ? 0x580de0 : r == Role::Gangster ? 0x580dc8 : 0x580b00;
        thiscall(0x4030f0, ref<addr>(kNames), {0, p + 4, ref<addr>(title)});
        return ref<Person>(p);
    }
    void change_wariness(int company, int amount) override { thiscall(0x4ffeb0, rivals(), {uint32_t(company), uint32_t(amount)}); }
    void change_wariness_of_player(int player, int amount) override { thiscall(0x4fcc30, rivals(), {uint32_t(player), uint32_t(amount)}); }
    void abducted(Restaurant& r, Person& p) override { thiscall(0x4ffef0, rivals(), {at(&r), at(&p)}); }
    void destroy_warehouse(Warehouse& w) override { thiscall(0x4871a0, g(), {at(&w)}); }
    void destroy_headquarters(Company& c) override { thiscall(0x4e3900, at(&c), {1}); }
    Warehouse* warehouse_in(Company& c, Building& b) override { return object<Warehouse>(thiscall(0x4e2330, at(&c), {at(&b)})); }
    Warehouse* supplier_of(Company& c, Restaurant& r) override { return object<Warehouse>(thiscall(0x4e23b0, at(&c), {at(&r)})); }
    Stock* take_from(Warehouse& w, int32_t key) override { return object<Stock>(thiscall(0x5142c0, at(&w), {uint32_t(key)})); }
    float stock_price(Company* c, City& city) override { thiscall(0x4e2410, at(c), {at(&city), 0}); return float(x87_result()); }
    void restock(Warehouse& w) override { thiscall(0x514330, at(&w)); }

    void play(Restaurant& r, Sound s) override { thiscall(0x548210, ref<addr>(kSound), {at(&r), uint32_t(s)}); }
    void play(CitySound s, bool only_when_city_is_shown) override { thiscall(only_when_city_is_shown ? 0x548300 : 0x5482e0, ref<addr>(kSound), {uint32_t(s)}); }
    void play_doorbell(Restaurant* r) override { thiscall(0x548480, ref<addr>(kSound), {at(r)}); }
    void say(int speaker, int sentence) override { thiscall(0x5499f0, ref<addr>(kSound), {uint32_t(speaker), uint32_t(sentence), 1}); }
    void say(Restaurant* r, Role role, int sentence) override { thiscall(0x549970, ref<addr>(kSound), {at(r), uint32_t(role), uint32_t(sentence), 1}); }
    void report_attack(Building& b, uint32_t what, uint32_t x, uint32_t y) {
        constexpr uint32_t kAttacks = 7; // one message of this kind for each building
        if (thiscall(0x48c020, g(), {kAttacks, at(&b)})) return;
        const uint32_t message = call(0x48bf90, {g(), what, 4, x, y, at(&b), ref<addr>(0x5828a8), ref<addr>(0x582188)});
        thiscall(0x48c040, g(), {message, kAttacks});
    }
    void report_ambush(Building& b) override { report_attack(b, 4, 2, 10); }
    void report_explosion(Building& b) override { report_attack(b, 5, ~0u, ~0u); }
    void start_countdown(Person& p, Countdown c) override { thiscall(0x504a90, at(&p), {uint32_t(c)}); }
    void task_event(TaskEvent e, int a, int b) override { thiscall(0x502f10, tasks(), {uint32_t(e), uint32_t(a), uint32_t(b)}); }
    void task_note(TaskEvent e, int v) override { thiscall(0x503250, tasks(), {uint32_t(e), uint32_t(v)}); }
    void task_failed_below(TaskEvent e, int v) override { thiscall(0x503180, tasks(), {uint32_t(e), uint32_t(v)}); }
    void goal_progress(int goal) override { thiscall(0x4f5fa0, goals(), {uint32_t(goal)}); }
    void set_goal(int goal, int v) override { thiscall(0x4f5f70, goals(), {uint32_t(goal), uint32_t(v)}); }
    void mission_finished() override { thiscall(0x4f6b50, goals()); }
    bool notify(WindowNews n) override {
        constexpr uint32_t kRestaurantWindow = 0x25c, kCityWindow = 0x264;
        const auto send = [&](uint32_t window, uint32_t message) {
            const addr w = ref<addr>(g() + window);
            if (w) thiscall(0x5301c0, w, {message, 0x23, 0});
            return w != 0;
        };
        switch (n) {
        case WindowNews::PersonGone: return send(kRestaurantWindow, 0xfffe79d7);
        case WindowNews::RestaurantRated: return send(kRestaurantWindow, 0xfffe79ec);
        case WindowNews::HeadquartersChanged: return send(kCityWindow, 0xfffe79d7);
        case WindowNews::WarehouseGone: return send(kCityWindow, 0xfffe79ed);
        }
        return false;
    }
} g_ports;

Person& self(Call& c) { return ref<Person>(c.r.ecx); }
template <class T> T& arg(Call& c, int i) { return ref<T>(c.args[i]); }

struct Entry { addr function; const char* name; std::array<uint8_t, 5> begins; uint32_t arg_bytes; Handler handler; };
const Entry kPeople[] = {
    {0x406e90, "step inside", {0x56, 0x57, 0x8b, 0x7c, 0x24}, 4, [](Call& c) { step_inside(arg<Person>(c, 0)); }},
    {0x40b110, "step of a guest outside", {0x83, 0xec, 0x08, 0x53, 0x55}, 8, [](Call& c) { step_guest_outside(arg<Person>(c, 0), int(c.args[1])); }},
    {0x40b400, "step outside", {0x51, 0x53, 0x55, 0x56, 0x8b}, 4, [](Call& c) { step_outside(arg<Person>(c, 0)); }},
    {0x505260, "remove sprite", {0x56, 0x8b, 0xf1, 0x8b, 0x86}, 0, [](Call& c) { c.r.eax = self(c).remove_sprite(); }},
    {0x505e00, "is moving", {0x56, 0x8b, 0xf1, 0x8b, 0x86}, 0, [](Call& c) { c.r.eax = self(c).is_moving(); }},
    {0x505e60, "place at node", {0x57, 0x8b, 0xb9, 0xc8, 0x00}, 8, [](Call& c) { self(c).place_at(object<Node>(c.args[1])); }},
    {0x505eb0, "place at point", {0x8b, 0x91, 0xc8, 0x00, 0x00}, 12, [](Call& c) { self(c).place_at(Point{int(c.args[1]), int(c.args[2])}); }},
    {0x505ef0, "position on the map", {0x8b, 0x81, 0xc8, 0x00, 0x00}, 12, [](Call& c) {
        if (!self(c).sprite()) return;
        const Point p = self(c).position();
        arg<int32_t>(c, 1) = p.x + kFeet.x;
        arg<int32_t>(c, 2) = p.y + kFeet.y;
    }},
    {0x506330, "make plan", {0x8b, 0x44, 0x24, 0x04, 0x56}, 4, [](Call& c) { self(c).make_plan(int(c.args[0])); }},
    {0x506d60, "guest waits", {0x53, 0x56, 0x8b, 0xf1, 0x57}, 4, [](Call& c) { guest_waits(self(c), int(c.args[0])); }},
    {0x507550, "set bubble", {0x56, 0x8b, 0xf1, 0x57, 0x8b}, 4, [](Call& c) { self(c).set_bubble(Bubble(int(c.args[0]))); }},
    {0x507a80, "stop walking", {0x56, 0x8b, 0xf1, 0x8b, 0x86}, 0, [](Call& c) { self(c).stop_walking(); }},
    {0x507c90, "walk about", {0xa1, 0x70, 0xc6, 0x57, 0x00}, 0, [](Call& c) { self(c).walk_about(); }},
    {0x507e20, "go to building", {0x56, 0x8b, 0xf1, 0x83, 0x7e}, 8, [](Call& c) { self(c).go_to(arg<Building>(c, 1), Errand(int(c.args[0]))); }},
    {0x508040, "restart animation", {0x8b, 0x81, 0xc8, 0x00, 0x00}, 0, [](Call& c) { self(c).restart_animation(); }},
    {0x5086e0, "redraw person", {0xa1, 0x70, 0xc6, 0x57, 0x00}, 0, [](Call& c) { self(c).redraw(); }},
    {0x509060, "start motion", {0x56, 0x57, 0x8b, 0x7c, 0x24}, 4, [](Call& c) { self(c).start_motion(int32_t(c.args[0])); }},
    {0x5090e0, "stop motion", {0x56, 0x8b, 0xf1, 0x8b, 0x86}, 0, [](Call& c) { self(c).stop_motion(); }},
    {0x509130, "set speed", {0x8b, 0x81, 0xc8, 0x00, 0x00}, 8, [](Call& c) { self(c).set_speed(std::bit_cast<double>(uint64_t(c.args[1]) << 32 | c.args[0])); }},
    {0x509240, "show health", {0x56, 0x8b, 0xf1, 0x8b, 0x86}, 0, [](Call& c) { self(c).show_health(); }},
    {0x5094a0, "rate restaurant", {0x8b, 0x44, 0x24, 0x04, 0x8b}, 8, [](Call& c) { rate_restaurant(self(c), arg<Restaurant>(c, 0), int(c.args[1])); }},
    {0x509c10, "avoid obstacles", {0x56, 0x8b, 0xf1, 0x57, 0x8b}, 0, [](Call& c) { self(c).avoid_obstacles(); }},
    {0x509cf0, "loses way", {0x81, 0xec, 0x24, 0x03, 0x00}, 4, [](Call& c) { c.r.eax = self(c).loses_way(arg<List>(c, 0)); }},
    {0x509e20, "tile of person", {0x83, 0xec, 0x08, 0x56, 0x8b}, 0, [](Call& c) { c.r.eax = at(self(c).tile()); }},
    {0x509eb0, "loses exit", {0x81, 0xec, 0x24, 0x03, 0x00}, 4, [](Call& c) { c.r.eax = self(c).loses_exit(arg<List>(c, 0)); }},
    {0x50a080, "settle in", {0x8b, 0x44, 0x24, 0x04, 0x8b}, 4, [](Call& c) { self(c).settle_in(arg<Building>(c, 0)); }},
    {0x50a0b0, "move home", {0x8b, 0x44, 0x24, 0x08, 0x56}, 8, [](Call& c) { self(c).move_home(int(c.args[0]), object<Building>(c.args[1])); }},
    {0x50ab30, "hide in building", {0x56, 0x8b, 0xf1, 0x8a, 0x86}, 4, [](Call& c) { self(c).hide_in(object<Building>(c.args[0])); }},
    {0x50abc0, "can be deleted", {0x8b, 0xc1, 0x8b, 0x48, 0x38}, 0, [](Call& c) { c.r.eax = can_be_deleted(self(c)); }},
    {0x50ac30, "show strength", {0x51, 0x56, 0x8b, 0xf1, 0x8b}, 0, [](Call& c) { self(c).show_strength(); }},
    {0x50ad00, "clear plate", {0x53, 0x56, 0x8b, 0xf1, 0x33}, 0, [](Call& c) { c.r.eax = at(clear_plate(self(c))); }},
    {0x50b5e0, "send official", {0x8a, 0x44, 0x24, 0x10, 0x56}, 16, [](Call& c) {
        send_official(self(c), arg<Restaurant>(c, 0), int(c.args[1]), int(c.args[2]), uint8_t(c.args[3]));
    }},
    {0x50b680, "send courier", {0x56, 0x8b, 0xf1, 0x6a, 0x10}, 8, [](Call& c) { send_courier(self(c), arg<Restaurant>(c, 0), Job(int(c.args[1]))); }},
    {0x50b6d0, "take weapon", {0x56, 0x8b, 0xf1, 0x33, 0xc0}, 4, [](Call& c) {
        // The argument is the weapon of a policeman, which he knows himself, or -1.
        self(c).take_weapon();
    }},
    {0x50bba0, "is being abducted", {0x53, 0x8b, 0x99, 0x64, 0x01}, 0, [](Call& c) { c.r.eax = is_being_abducted(self(c)); }},
    {0x50bbf0, "return stock", {0x56, 0x57, 0x8b, 0xf9, 0x83}, 4, [](Call& c) { c.r.eax = self(c).return_stock(arg<Restaurant>(c, 0)); }},
    {0x50bc40, "give up job", {0x51, 0x53, 0x56, 0x8b, 0xf1}, 0, [](Call& c) { self(c).give_up_job(); }},
    {0x50be00, "send bomber to warehouse", {0x56, 0x8b, 0xf1, 0x6a, 0x1d}, 4, [](Call& c) { send_bomber(self(c), arg<Building>(c, 0), Job::BlowUpWarehouse); }},
    {0x50be30, "send bomber to headquarters", {0x56, 0x8b, 0xf1, 0x6a, 0x05}, 4, [](Call& c) { send_bomber(self(c), arg<Building>(c, 0), Job::BlowUpHeadquarters); }},
    {0x50be60, "send to restaurant", {0x8b, 0x44, 0x24, 0x04, 0x56}, 8, [](Call& c) { send_to_restaurant(self(c), arg<Restaurant>(c, 0), Job(int(c.args[1]))); }},
    {0x50be90, "send to abduct", {0x8b, 0x44, 0x24, 0x04, 0x56}, 12, [](Call& c) {
        send_to_restaurant(self(c), arg<Restaurant>(c, 0), Job(int(c.args[1])));
        self(c).victim() = int32_t(c.args[2]);
    }},
    {0x50bed0, "send armed", {0x56, 0x8b, 0xf1, 0x6a, 0xff}, 8, [](Call& c) { send_armed(self(c), arg<Restaurant>(c, 0), Job(int(c.args[1]))); }},
    {0x50bf00, "send to lie in wait", {0x56, 0x8b, 0xf1, 0x6a, 0xff}, 4, [](Call& c) { send_armed(self(c), arg<Restaurant>(c, 0), Job::WaitForAnybody); }},
    {0x50e200, "planned stays", {0x56, 0x8b, 0x74, 0x24, 0x08}, 4, [](Call& c) { c.r.eax = uint32_t(self(c).planned_stays(arg<Building>(c, 0))); }},
    {0x50e2a0, "end shift", {0x8a, 0x44, 0x24, 0x08, 0x56}, 8, [](Call& c) { self(c).end_shift(object<Restaurant>(c.args[0]), uint8_t(c.args[1])); }},
    {0x50e4e0, "invite to stadium", {0x56, 0x8b, 0xf1, 0x8b, 0x46}, 0, [](Call& c) { invite_to_stadium(self(c)); }},
    {0x50e520, "end of match", {0x8b, 0x41, 0x74, 0xc7, 0x81}, 0, [](Call& c) { end_of_match(self(c)); }},
    {0x50e550, "staff problem", {0x53, 0x8b, 0xd9, 0x8b, 0x0d}, 0, [](Call& c) { c.r.eax = uint32_t(staff_problem(self(c))); }},
    {0x50e730, "appear at building", {0x53, 0x56, 0x8b, 0xf1, 0x57}, 8, [](Call& c) { self(c).appear_at(arg<Building>(c, 0), c.args[1]); }},
    {0x50e7a0, "is walking", {0x56, 0x8b, 0xf1, 0x8b, 0x86}, 0, [](Call& c) { c.r.eax = self(c).is_walking(); }},
    {0x50e810, "weapon", {0x8b, 0x81, 0x0c, 0x01, 0x00}, 0, [](Call& c) { c.r.eax = uint32_t(self(c).weapon()); }},
    {0x50e850, "set job", {0xa1, 0x70, 0xc6, 0x57, 0x00}, 4, [](Call& c) { self(c).set_job(Job(int(c.args[0]))); }},
    {0x50e890, "set state", {0xa1, 0x70, 0xc6, 0x57, 0x00}, 4, [](Call& c) { self(c).set_state(State(int(c.args[0]))); }},
};
} // namespace

void install_people() {
    set_people_ports(g_ports);
    for (const Entry& e : kPeople) replace(e.function, e.name, e.begins, e.handler, e.arg_bytes);
}
} // namespace pc2::port
