// Players, their advertising, and people in saved games.
#include <cstdio>
#include "port/guest_io.h"
#include "port/internal.h"
#include "port/port.h"
#include "sim/campaign.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/person.h"
#include "sim/player_ports.h"

namespace pc2::port {
using namespace guest;
namespace {
using namespace sim;
constexpr addr kNews = 0x304;                               // messages, in the game object
constexpr uint32_t kNobody = ~0u;

addr at(const void* p) { return to_guest(p); }
uint32_t stream_of(Reader& r) { return static_cast<FileReader&>(r).stream(); }
uint32_t stream_of(Writer& w) { return static_cast<FileWriter&>(w).stream(); }
template <class T> T* construct(addr constructor, uint32_t bytes, Reader* from) {
    return ptr<T>(thiscall(constructor, at(host().allocate(bytes)), {from ? stream_of(*from) : 0}));
}

struct Ports final : PlayerPorts {
    addr news() { return at(&game()) + kNews; }
    const PlayerChoice& choice() override { return ref<PlayerChoice>(0x57c1f8); }
    void destroy(Object* o) override { thiscall(ref<addr>(o->vtable()), at(o), {1}); }
    Medal* load_medal(Reader& in) override { return construct<Medal>(0x5019d0, sizeof(Medal), &in); }
    void save_medal(Medal& m, Writer& out) override { thiscall(0x501a40, at(&m), {stream_of(out)}); }
    Missions* new_missions(Reader* in) override { return construct<Missions>(0x501aa0, Missions::kBytes, in); }
    void save_missions(Missions& m, Writer& out) override { thiscall(0x501cb0, at(&m), {stream_of(out)}); }
    Player::Tasks* new_tasks(Reader* in) override { return construct<Player::Tasks>(0x4f5df0, Player::Tasks::kBytes, in); }
    void save_tasks(Player::Tasks& t, Writer& out) override { thiscall(0x4f5ee0, at(&t), {stream_of(out)}); }

    void pass_hour(Missions& m, int32_t hour) override { thiscall(0x504430, at(&m), {uint32_t(hour)}); }
    void pass_hour(Player::Tasks& t, int32_t hour) override { thiscall(0x4f6b80, at(&t), {uint32_t(hour)}); }
    bool has_missions() override { return ref<uint8_t>(0x57bb3e) == 1; }
    void choose_mission(Missions& m) override { thiscall(0x502ce0, at(&m), {kNobody, kNobody, kNobody, kNobody, kNobody, kNobody, kNobody}); }
    int32_t announce_mission() override { return int32_t(call(0x54aa10, {news(), 0x21, 1, kNobody, kNobody, 0, ref<addr>(0x580d60), ref<addr>(0x582e4c)})); }
    void survived(Missions& of_first_player, Missions& m) override {
        constexpr uint32_t kSurvive = 0x23;
        thiscall(0x503250, at(&of_first_player), {kSurvive, kNobody});
        thiscall(0x502f10, at(&m), {kSurvive, kNobody, kNobody});
    }
    void remove_message(int32_t id) override { thiscall(0x54acc0, news(), {uint32_t(id), 1}); }
    void close_mission_window() override {
        constexpr uint32_t kMissionWindow = 0x11d7;
        const addr g = at(&game());
        if (ref<addr>(g + 0x268) && ref<uint32_t>(g + 0x278) == kMissionWindow) thiscall(0x482890, g);
    }
    void punish(Missions& m) override {
        thiscall(0x503b20, at(&m));
        call(0x54a980, {news(), 0x24, 0, kNobody, kNobody, 0, ref<addr>(0x581c14), kTwoLines, ref<addr>(0x582968), ref<addr>(0x583ef0 + uint32_t(m.punishment()) * 4)});
    }
    void forget_mission(Missions& m) override { thiscall(0x503280, at(&m)); }
    double turnover(Company& c, int32_t day) override {
        thiscall(0x4e0920, at(&c), {kNobody, uint32_t(day)});
        double d;
        asm volatile("fstpl %0" : "=m"(d) : : "st");        // the way back leaves the x87 alone
        return d;
    }
    void tell_talent(Talent t, int32_t level) override {
        constexpr struct { addr levels, talent; } kTexts[] = {{0x583044, 0x581694}, {0x583034, 0x582f88}, {0x583004, 0x5828d8}, {0x582ff4, 0x581ef0}, {0x583024, 0x5811f0}, {0x583014, 0x582d7c}};
        const auto& [levels, talent] = kTexts[int(t)];
        char* const text = &scratch<char>();
        std::snprintf(text, 512, "%s \n %s", ptr<char>(ref<addr>(levels + uint32_t(level) * 4)), ptr<char>(ref<addr>(talent)));
        call(0x54a980, {news(), 0x15, 0, 1, 2, 0, ref<addr>(0x580bc0), at(text)});
    }
private:
    static constexpr addr kTwoLines = 0x5729bc;             // "%s \n %s"
} g_ports;

template <class T> T& self(const Call& c) { return ref<T>(c.r.ecx); }
struct Entry { addr function; const char* name; std::array<uint8_t, 5> begins; uint32_t arg_bytes; Handler handler; };
const Entry kEntries[] = {
    {0x5049a0, "create saved person", {0x6a, 0xff, 0x68, 0x4c, 0xa2}, 4, [](Call& c) {
        Person& p = self<Person>(c);
        p.orders().create(0);
        p.seen().create(0);
        p.vtable() = host().vtable(Class::Person);
        p.listed_in() = nullptr;
        FileReader in(c.args[0]);
        p.load(in);
        c.r.eax = c.r.ecx;
    }},
    {0x5053d0, "save person", {0x83, 0xec, 0x0c, 0x53, 0x55}, 4, [](Call& c) { FileWriter out(c.args[0]); self<Person>(c).save(out); }},
    {0x505910, "load person", {0x83, 0xec, 0x10, 0x53, 0x55}, 4, [](Call& c) { FileReader in(c.args[0]); self<Person>(c).load(in); }},
    {0x50e8e0, "create player", {0x6a, 0xff, 0x68, 0x5e, 0xa3}, 4, [](Call& c) {
        if (c.args[0]) { FileReader in(c.args[0]); self<Player>(c).create(in); }
        else self<Player>(c).create();
        c.r.eax = c.r.ecx;
    }},
    {0x50e9c0, "delete player", {0x56, 0x8b, 0xf1, 0xe8, 0x18}, 4, [](Call& c) { c.r.eax = at(self<Player>(c).destroy_and_release(int32_t(c.args[0]))); }},
    {0x50ea90, "save player", {0x51, 0x53, 0x56, 0x8b, 0x74}, 4, [](Call& c) { FileWriter out(c.args[0]); self<Player>(c).save(out); }},
    {0x50efb0, "set company of player", {0x8b, 0x44, 0x24, 0x04, 0x89}, 4, [](Call& c) { self<Player>(c).company() = int32_t(c.args[0]); }},
    {0x50efc0, "become computer player", {0xc7, 0x81, 0x84, 0x00, 0x00}, 0, [](Call& c) { self<Player>(c).become_computer(); }},
    {0x50efe0, "hour of player", {0x81, 0xec, 0x04, 0x02, 0x00}, 12, [](Call& c) { self<Player>(c).pass_hour(int32_t(c.args[0])); }},
    {0x50f4c0, "create missions", {0x6a, 0xff, 0x68, 0xe6, 0xa3}, 0, [](Call& c) { self<Player>(c).create_missions(); }},
    {0x50f590, "take choice", {0xa1, 0xf8, 0xc1, 0x57, 0x00}, 0, [](Call& c) { self<Player>(c).take_choice(); }},
    {0x50f630, "create campaign", {0x8b, 0xc1, 0x83, 0xca, 0xff}, 0, [](Call& c) { self<Campaign>(c).create(); c.r.eax = c.r.ecx; }},
    {0x50f670, "delete campaign", {0x56, 0x8b, 0xf1, 0xe8, 0xb8}, 4, [](Call& c) { c.r.eax = at(self<Campaign>(c).destroy_and_release(int32_t(c.args[0]))); }},
    {0x50f690, "create saved campaign", {0x8b, 0x44, 0x24, 0x04, 0x56}, 4, [](Call& c) { FileReader in(c.args[0]); self<Campaign>(c).load(in); c.r.eax = c.r.ecx; }},
    {0x50f6b0, "save campaign", {0x56, 0x8b, 0xf1, 0x57, 0x8b}, 4, [](Call& c) { FileWriter out(c.args[0]); self<Campaign>(c).save(out); }},
    {0x50f7f0, "strength of campaign", {0x8b, 0x44, 0x24, 0x04, 0x83}, 4, [](Call& c) { c.r.eax = uint32_t(self<Campaign>(c).strength(int32_t(c.args[0]))); }},
    {0x50f840, "rating of campaign", {0x53, 0x55, 0x8b, 0x6c, 0x24}, 4, [](Call& c) { c.r.eax = uint32_t(self<Campaign>(c).rating(int32_t(c.args[0]))); }},
    {0x50f870, "rating of campaign by group", {0x83, 0xec, 0x14, 0x8b, 0x44}, 8, [](Call& c) { c.r.eax = uint32_t(self<Campaign>(c).rating_for(int32_t(c.args[0]), int32_t(c.args[1]))); }},
    {0x50fb40, "set kind of campaign", {0x8b, 0x44, 0x24, 0x04, 0x89}, 4, [](Call& c) { self<Campaign>(c).set_kind(Campaign::Kind(int32_t(c.args[0]))); }},
    {0x50fb70, "start campaign", {0x56, 0x57, 0x8b, 0x7c, 0x24}, 8, [](Call& c) { self<Campaign>(c).start(int32_t(c.args[0]), int32_t(c.args[1])); }},
    {0x50fba0, "expected effect of campaign", {0x8b, 0x44, 0x24, 0x04, 0x50}, 4, [](Call& c) { c.r.eax = uint32_t(self<Campaign>(c).expected_effect(int32_t(c.args[0]))); }},
    {0x50fbe0, "length of bar", {0x8b, 0x44, 0x24, 0x04, 0x83}, 0, [](Call& c) { c.r.eax = uint32_t(bar_length(int32_t(c.args[0]))); }},
};
} // namespace

void connect_players() { set_player_ports(g_ports); }
void install_players() {
    for (const Entry& e : kEntries) replace(e.function, e.name, e.begins, e.handler, e.arg_bytes);
}
} // namespace pc2::port
