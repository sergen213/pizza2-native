// Goals of missions, the creation of people, the object of the computer players, and what others ask of a map.
#include "sim/goals.h"
#include "core/log.h"
#include "port/guest_io.h"
#include "port/port.h"
#include "port/replacement.h"
#include "sim/employee.h"
#include "sim/game.h"
#include "sim/map.h"
#include "sim/person.h"
#include "sim/restaurant.h"
#include "sim/rivals.h"

namespace pc2::port {
using namespace guest;
namespace {
using namespace sim;
constexpr uint32_t kEverything = uint32_t(-1);
template <class T> addr at(T& object) { return to_guest(&object); }
addr game_at() { return at(game()); }

struct GoalAdapter final : GoalPorts {
    static int32_t on(addr function, Company& c, std::initializer_list<uint32_t> args = {}) { return int32_t(thiscall(function, at(c), args)); }
    int32_t headquarters_level(Company& c) override { return on(0x4e2280, c); }
    int32_t built_restaurants(Company& c) override { return on(0x4de710, c); }
    int32_t most_sold(Company& c, int32_t day) override { return on(0x4e2c40, c, {uint32_t(day)}); }
    int32_t all_sold(Company& c, int32_t day) override { return on(0x4e2ca0, c, {uint32_t(day)}); }
    int32_t average_worker(Company& c) override { return on(0x4e2d00, c); }
    int32_t share_of_visits(int32_t group, int32_t company) override { return int32_t(thiscall(0x48c920, game_at(), {uint32_t(group), uint32_t(company)})); }
    int32_t share_of_sales(int32_t company) override { return int32_t(thiscall(0x48ca10, game_at(), {uint32_t(company)})); }
    void announce_victory() override { call(0x48bf90, {game_at(), 0x25, 6, 1, 4, 0, phrase(165), phrase(166)}); }
    void leave_game(Screen next) override {
        ref<Screen>(0x57c5c0) = next;
        thiscall(0x528190, ref<addr>(0x57c5e0), {uint32_t(-0x18684), 0});
    }
} g_goals;

struct PersonAdapter final : PersonCreationPorts {
    void set_bubble(Person& p, Bubble b) override { thiscall(0x507550, at(p), {uint32_t(b)}); }
    void make_plan(Person& p) override { thiscall(0x506330, at(p), {kEverything}); }
    void place_at(Person& p, Node* n) override { thiscall(0x505e60, at(p), {0, to_guest(n)}); }
    void set_gait(Person& p, int32_t gait) override { thiscall(0x50e4c0, at(p), {uint32_t(gait)}); }
    void load(Person& p, Reader& r) override { thiscall(0x505910, at(p), {static_cast<FileReader&>(r).stream()}); }
    void remove_figure(Person& p) override { thiscall(0x505260, at(p)); }
} g_people;

struct RivalsAdapter final : RivalsLifePorts {
    static constexpr addr kThread = 0x4f6da0;
    Object* open_drawing() override { return ptr<Object>(thiscall(0x539ea0, ref<addr>(0x57c5c8))); }
    void close_drawing(Object& o) override { thiscall(ref<addr>(o.vtable()), at(o), {1}); }
    void create_section(void* s) override { call(ref<addr>(0x55c174), {to_guest(s)}); }
    void destroy_section(void* s) override { call(ref<addr>(0x55c1c0), {to_guest(s)}); }
    void start_thread(Rivals& r) override { call(0x54f167, {kThread, 0, at(r)}); }
    void sleep(uint32_t ms) override { call(ref<addr>(0x55c08c), {ms}); }
    void thread_hangs(int32_t position) override { log::warn(log::Cat::App, "the thread of the computer players does not end; position {}", position); }
} g_rivals;

Goals& goals(const Call& c) { return ref<Goals>(c.r.ecx); }
Map& map(const Call& c) { return ref<Map>(c.r.ecx); }
Person& person(const Call& c) { return ref<Person>(c.r.ecx); }
Rivals& rivals(const Call& c) { return ref<Rivals>(c.r.ecx); }

constexpr Replacement kFunctions[] = {
    // --- goals
    {0x4f5df0, "create goals", {0x8b, 0x44, 0x24, 0x04, 0x56}, [](Call& c) { if (c.args[0]) { FileReader r(c.args[0]); goals(c).create(r); } else goals(c).create(); c.r.eax = c.r.ecx; }, 4, true},
    {0x4f5e50, "load goals", {0x56, 0x8b, 0xf1, 0x57, 0x8b}, [](Call& c) { FileReader r(c.args[0]); goals(c).load(r); }, 4, true},
    {0x4f5ee0, "save goals", {0x56, 0x8b, 0xf1, 0x57, 0x8b}, [](Call& c) { FileWriter w(c.args[0]); goals(c).save(w); }, 4, true},
    native<&Goals::set_progress>(0x4f5f70, "progress of goal", {0x8b, 0x54, 0x24, 0x04, 0x56}),
    native<&Goals::add_progress>(0x4f5fa0, "one more for goal", {0x8b, 0x54, 0x24, 0x04, 0x56}),
    native<&Goals::break_series>(0x4f5fc0, "series is broken", {0xc7, 0x41, 0x28, 0x00, 0x00}),
    native<&Goals::check>(0x4f5fd0, "check goals", {0x83, 0xec, 0x38, 0x53, 0x55}),
    native<&lose_campaign>(0x4f6b50, "campaign is lost", {0xa0, 0x20, 0xbb, 0x57, 0x00}),
    native<&Goals::pass_hour>(0x4f6b80, "goals pass hour", {0x56, 0x8b, 0xf1, 0x8a, 0x86}),
    // --- maps
    native<&Map::random_floor>(0x4f50d0, "random floor", {0xb8, 0x94, 0x3e, 0x00, 0x00}),
    native<&Map::random_store_floor>(0x4f5260, "random floor of store", {0xb8, 0xe8, 0x2e, 0x00, 0x00}),
    native<&Map::beside_nearest_furniture>(0x4f5310, "beside nearest furniture", {0x6a, 0xff, 0x68, 0x8b, 0xa0}),
    native<&Map::store_places>(0x4f55e0, "places in store", {0x51, 0x8b, 0x51, 0x20, 0x53}),
    native<&Map::load_floor>(0x4f5660, "load floor", {0x64, 0xa1, 0x00, 0x00, 0x00}),
    {0x4f5730, "place of picture", {0x8b, 0x44, 0x24, 0x14, 0x56}, [](Call& c) {
        Size size;
        const Cell& cell = ref<Cell>(c.args[0]);
        const Point p = map(c).place_in_view(cell, *map(c).largest_sprite(cell, size));
        for (int i = 0; const int32_t v : {p.x, p.y, size.width, size.height}) ref<int32_t>(c.args[++i]) = v;
    }, 20, true},
    native<&Map::show_colour>(0x4f5770, "show colour", {0x8b, 0x44, 0x24, 0x04, 0x8b}),
    native<&Map::show_lights>(0x4f57a0, "show lights", {0x8b, 0x44, 0x24, 0x04, 0x56}),
    native<&Map::redraw_ghost>(0x4f58e0, "redraw ghost", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    {0x4f5990, "area of object", {0x83, 0xec, 0x24, 0x53, 0x8b}, [](Call& c) {
        if (!c.args[0] || !ref<Cell>(c.args[0]).state) return;
        if (!c.args[1]) return map(c).redraw_object(ref<Cell>(c.args[0]));
        constexpr int32_t kAround = 50;
        const Rect r = map(c).object_area(ref<Cell>(c.args[0]));
        ref<Rect>(c.args[1]) = {r.left - kAround, r.top - kAround, r.right + kAround, r.bottom + kAround};
    }, 8, true},
    native<&Map::redraw_table>(0x4f5bb0, "redraw table", {0x83, 0xec, 0x14, 0x8b, 0x54}),
    {0x4f5c20, "visible part", {0x8b, 0x91, 0x6c, 0x01, 0x01}, [](Call& c) { ref<Rect>(c.args[0]) = map(c).visible_part(); }, 4, true},
    {0x4f5db0, "clear marks", {0x8b, 0x44, 0x24, 0x04, 0x33}, [](Call& c) { if (c.args[0]) clear_marks(ref<Cell>(c.args[0])); }, 4, true},
    // --- people
    {0x504610, "create person", {0x6a, 0xff, 0x68, 0x1c, 0xa2}, [](Call& c) { person(c).create(Role(c.args[0]), int32_t(c.args[1]), int32_t(c.args[2]), ptr<Restaurant>(c.args[3]), Profession(c.args[4])); c.r.eax = c.r.ecx; }, 20, true},
    {0x5049a0, "create saved person", {0x6a, 0xff, 0x68, 0x4c, 0xa2}, [](Call& c) { FileReader r(c.args[0]); person(c).create(r); c.r.eax = c.r.ecx; }, 4, true},
    native<&Person::destroy>(0x504a20, "destroy person", {0x6a, 0xff, 0x68, 0x7c, 0xa2}),
    native<&Person::start_countdown>(0x504a90, "start countdown", {0x8b, 0x44, 0x24, 0x04, 0x56}),
    {0x504e90, "create figure", {0x64, 0xa1, 0x00, 0x00, 0x00}, [](Call& c) { person(c).create_figure(c.args[0], c.args[1] == kEverything ? person(c).role() : Role(c.args[1]), Profession(c.args[2])); }, 12, true},
    // --- computer players
    {0x4f6da0, "thread of the computer players", {0xff, 0x15, 0x74, 0xc0, 0x55}, [](Call& c) { ref<Rivals>(c.args[0]).run(); }, 0, true},
    {0x4f6d30, "create computer players", {0x56, 0x57, 0x8b, 0xf1, 0x33}, [](Call& c) { rivals(c).construct(); c.r.eax = c.r.ecx; }, 0, true},
    {0x4f6dd0, "load computer players", {0x53, 0x8b, 0x5c, 0x24, 0x08}, [](Call& c) { FileReader r(c.args[0]); rivals(c).load(r); }, 4, true},
    {0x4f6e20, "save computer players", {0x51, 0x53, 0x8b, 0x5c, 0x24}, [](Call& c) { FileWriter w(c.args[0]); rivals(c).save(w); }, 4, true},
    native<&Rivals::destruct>(0x4fc720, "destroy computer players", {0x53, 0x56, 0x8b, 0xf1, 0x57}),
};
} // namespace

void connect_goals() {
    set_goal_ports(g_goals);
    set_person_creation_ports(g_people);
    set_rivals_life_ports(g_rivals);
}
void install_goals() { install(kFunctions); }
} // namespace pc2::port
