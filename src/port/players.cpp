// Players, their advertising, and people in saved games.
#include "port/guest_io.h"
#include "port/internal.h"
#include "port/port.h"
#include "port/replacement.h"
#include "sim/ad_campaign.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/person.h"
#include "sim/player_ports.h"

namespace pc2::port {
using namespace guest;
namespace {
using namespace sim;
addr at(const void* p) { return to_guest(p); }

struct Ports final : PlayerPorts {
    const PlayerChoice& choice() override { return ref<PlayerChoice>(0x57c1f8); }
} g_ports;

template <class T> T& self(const Call& c) { return ref<T>(c.r.ecx); }
constexpr Replacement kFunctions[] = {
    {0x5053d0, "save person",   {0x83, 0xec, 0x0c, 0x53, 0x55}, [](Call& c) { FileWriter out(c.args[0]); self<Person>(c).save(out); }, 4, true},
    {0x505910, "load person",   {0x83, 0xec, 0x10, 0x53, 0x55}, [](Call& c) { FileReader in(c.args[0]); self<Person>(c).load(in); }, 4, true},
    {0x50e8e0, "create player", {0x6a, 0xff, 0x68, 0x5e, 0xa3}, [](Call& c) {
        if (c.args[0]) { FileReader in(c.args[0]); self<Player>(c).create(in); }
        else self<Player>(c).create();
        c.r.eax = c.r.ecx;
    }, 4, true},
    {0x50e9c0, "delete player", {0x56, 0x8b, 0xf1, 0xe8, 0x18}, [](Call& c) {
        c.r.eax = at(self<Player>(c).destroy_and_release(int32_t(c.args[0])));
    }, 4, true},
    {0x50ea90, "save player",                 {0x51, 0x53, 0x56, 0x8b, 0x74}, [](Call& c) { FileWriter out(c.args[0]); self<Player>(c).save(out); }, 4, true},
    {0x50efb0, "set company of player",       {0x8b, 0x44, 0x24, 0x04, 0x89}, [](Call& c) { self<Player>(c).company() = int32_t(c.args[0]); }, 4, true},
    {0x50efc0, "become computer player",      {0xc7, 0x81, 0x84, 0x00, 0x00}, [](Call& c) { self<Player>(c).become_computer(); }, 0, true},
    {0x50efe0, "hour of player",              {0x81, 0xec, 0x04, 0x02, 0x00}, [](Call& c) { self<Player>(c).pass_hour(int32_t(c.args[0])); }, 12, true},
    {0x50f4c0, "create missions",             {0x6a, 0xff, 0x68, 0xe6, 0xa3}, [](Call& c) { self<Player>(c).create_missions(); }, 0, true},
    {0x50f590, "take choice",                 {0xa1, 0xf8, 0xc1, 0x57, 0x00}, [](Call& c) { self<Player>(c).take_choice(); }, 0, true},
    {0x50f630, "create campaign",             {0x8b, 0xc1, 0x83, 0xca, 0xff}, [](Call& c) { self<AdCampaign>(c).create(); c.r.eax = c.r.ecx; }, 0, true},
    {0x50f670, "delete campaign", {0x56, 0x8b, 0xf1, 0xe8, 0xb8}, [](Call& c) {
        c.r.eax = at(self<AdCampaign>(c).destroy_and_release(int32_t(c.args[0])));
    }, 4, true},
    {0x50f690, "create saved campaign", {0x8b, 0x44, 0x24, 0x04, 0x56}, [](Call& c) {
        FileReader in(c.args[0]);
        self<AdCampaign>(c).load(in);
        c.r.eax = c.r.ecx;
    }, 4, true},
    {0x50f6b0, "save campaign", {0x56, 0x8b, 0xf1, 0x57, 0x8b}, [](Call& c) { FileWriter out(c.args[0]); self<AdCampaign>(c).save(out); }, 4, true},
    {0x50f7f0, "strength of campaign", {0x8b, 0x44, 0x24, 0x04, 0x83}, [](Call& c) {
        c.r.eax = uint32_t(self<AdCampaign>(c).strength(int32_t(c.args[0])));
    }, 4, true},
    {0x50f840, "rating of campaign", {0x53, 0x55, 0x8b, 0x6c, 0x24}, [](Call& c) {
        c.r.eax = uint32_t(self<AdCampaign>(c).rating(int32_t(c.args[0])));
    }, 4, true},
    {0x50f870, "rating of campaign by group", {0x83, 0xec, 0x14, 0x8b, 0x44}, [](Call& c) {
        c.r.eax = uint32_t(self<AdCampaign>(c).rating_for(int32_t(c.args[0]), int32_t(c.args[1])));
    }, 8, true},
    {0x50fb40, "set kind of campaign", {0x8b, 0x44, 0x24, 0x04, 0x89}, [](Call& c) {
        self<AdCampaign>(c).set_kind(AdCampaign::Kind(int32_t(c.args[0])));
    }, 4, true},
    {0x50fb70, "start campaign", {0x56, 0x57, 0x8b, 0x7c, 0x24}, [](Call& c) { self<AdCampaign>(c).start(int32_t(c.args[0]), int32_t(c.args[1])); }, 8, true},
    {0x50fba0, "expected effect of campaign", {0x8b, 0x44, 0x24, 0x04, 0x50}, [](Call& c) {
        c.r.eax = uint32_t(self<AdCampaign>(c).expected_effect(int32_t(c.args[0])));
    }, 4, true},
    {0x50fbe0, "length of bar",               {0x8b, 0x44, 0x24, 0x04, 0x83}, [](Call& c) { c.r.eax = uint32_t(bar_length(int32_t(c.args[0]))); }, 4, true},
};
} // namespace

void connect_players() { set_player_ports(g_ports); }
void install_players() {
    install(kFunctions);
}
} // namespace pc2::port
