#include "port/missions.h"
#include "port/guest_io.h"
#include "port/port.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/medal.h"
#include "sim/missions.h"
#include "sim/person.h"

namespace pc2::port {
using namespace guest;
namespace {
using sim::Company, sim::Medal, sim::Missions;
constexpr addr kGame = 0x57c670;

struct Ports final : sim::MissionPorts {
    static addr game_at() { return ref<addr>(kGame); }
    static addr letters() { return game_at() + 0x304; }
    template <class... A> static uint32_t on(addr function, Company& c, A... args) { return thiscall(function, to_guest(&c), {uint32_t(args)...}); }
    // The addresses of the texts are where the program keeps pointers to them.
    static void tell(uint32_t picture, addr title, addr text, addr effect) {
        constexpr addr kTwoLines = 0x5729bc;
        call(0x54a980, {letters(), picture, 0, uint32_t(-1), uint32_t(-1), 0, ref<addr>(title), kTwoLines, ref<addr>(text), ref<addr>(effect)});
    }

    int32_t staff(Company& c, sim::Role role) override { return int32_t(on(0x4e1d40, c, role)); }
    double sales(Company& c) override { on(0x4e09e0, c, -1, -1, -1); return take_float(); }
    int32_t level(Company& c) override { return int32_t(on(0x4e2280, c)); }
    static constexpr int32_t kOther = 0x18;             // of the incomes and the expenses
    void earn(Company& c, float amount, int32_t day, bool counts_for_missions) override { on(0x4e0c40, c, kOther, bits(amount), day, !counts_for_missions); }
    void pay(Company& c, float amount, int32_t day) override { on(0x4e0b60, c, kOther, bits(amount), false, day); }
    void recipes_changed(Company& c) override { on(0x4ddd20, c); }
    int32_t usual_supplier(Company& c) override { return int32_t(on(0x4e2a20, c)); }

    void change_opinion(int32_t company, int32_t percent, int32_t group) override { thiscall(0x48c2c0, game_at(), {uint32_t(company), uint32_t(percent), uint32_t(group)}); }
    void move_guests(int32_t count, int32_t company, bool come) override { thiscall(0x48c400, game_at(), {uint32_t(count), uint32_t(company), uint32_t(come ? 1 : -1)}); }

    void remove_letter(int32_t id) override { thiscall(0x54acc0, letters(), {uint32_t(id), 1}); }
    void close_letter() override {
        constexpr uint32_t kMissionWindow = 0x11d7;
        if (ref<addr>(game_at() + 0x268) && ref<uint32_t>(game_at() + 0x278) == kMissionWindow) thiscall(0x482890, game_at());
    }
    void tell_success(sim::Reward r) override { tell(0x23, 0x582c08, 0x581218, addr(0x583e10 + int32_t(r) * 4)); }
    void tell_failure(sim::Punishment p) override { tell(0x24, 0x581c14, 0x582968, addr(0x583ef0 + int32_t(p) * 4)); }
    void refresh(News news) override {
        constexpr uint32_t kStatistics = 0x264, kCityMap = 0x25c;      // of the game: open windows
        const uint32_t what = news == News::Success ? 0xfffe79ea : news == News::Failure ? 0xfffe79eb : 0xfffe79ec;
        if (const addr window = ref<addr>(game_at() + (news == News::Stars ? kCityMap : kStatistics))) thiscall(0x5301c0, window, {what, 0x23, 0});
    }
} g_ports;

// The constructors take a stream or 0, the deleting destructors a flag whether the memory is theirs.
template <class T> void create(Call& c) {
    auto& self = ref<T>(c.r.ecx);
    if (c.args[0]) { FileReader r(c.args[0]); self.create(r); }
    else self.create();
    c.r.eax = c.r.ecx;
}
template <class T> void load(Call& c) { FileReader r(c.args[0]); ref<T>(c.r.ecx).load(r); }
template <class T> void save(Call& c) { FileWriter w(c.args[0]); ref<T>(c.r.ecx).save(w); }
template <class T> void delete_object(Call& c) {
    ref<T>(c.r.ecx).destroy();
    if (c.args[0] & 1) sim::host().release(&ref<T>(c.r.ecx));
    c.r.eax = c.r.ecx;
}

constexpr Replacement kFunctions[] = {
    {0x5019d0, "create medal", {0x8b, 0x44, 0x24, 0x04, 0x56}, create<Medal>, 4, true},
    {0x501a10, "delete medal", {0x56, 0x8b, 0xf1, 0xe8, 0x18}, delete_object<Medal>, 4, true},
    native<&Medal::destroy>(0x501a30, "destroy medal", {0xc7, 0x01, 0x60, 0xc6, 0x55}),
    {0x501a40, "save medal", {0x56, 0x8b, 0xf1, 0x57, 0x8b}, save<Medal>, 4, true},
    {0x501a70, "load medal", {0x56, 0x8b, 0xf1, 0x57, 0x8b}, load<Medal>, 4, true},
    {0x501aa0, "create missions", {0x6a, 0xff, 0x68, 0xeb, 0xa1}, create<Missions>, 4, true},
    {0x501b50, "delete missions", {0x56, 0x8b, 0xf1, 0xe8, 0x18}, delete_object<Missions>, 4, true},
    native<&Missions::destroy>(0x501b70, "destroy missions", {0xc7, 0x01, 0x64, 0xc6, 0x55}),
    {0x501b80, "load missions", {0x51, 0x53, 0x56, 0x8b, 0x74}, load<Missions>, 4, true},
    {0x501cb0, "save missions", {0x51, 0x53, 0x56, 0x8b, 0xf1}, save<Missions>, 4, true},
    native<&Missions::underworld_talent>(0x501df0, "talent for the underworld", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    native<&Missions::underworld_staff>(0x501e40, "staff for the underworld", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    native<&Missions::wealth>(0x501ea0, "wealth", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    native<&Missions::score_share>(0x501f00, "share of the scores", {0x56, 0x57, 0x33, 0xf6, 0x33}),
    native<&Missions::best_restaurant>(0x501f90, "best restaurant", {0x83, 0xec, 0x08, 0xa1, 0x70}),
    native<&Missions::best_staff>(0x502030, "best staff", {0x83, 0xec, 0x14, 0xa1, 0x70}),
    native<&Missions::bad_reputation>(0x502120, "bad reputation", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    native<&Missions::public_talent>(0x502180, "talent for the public", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    native<&Missions::business_talent>(0x5021d0, "talent for business", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    native<&Missions::income_share>(0x502220, "share of the sales", {0x51, 0x56, 0xc7, 0x44, 0x24}),
    native<&Missions::crime_share>(0x5022d0, "share of the crimes", {0x56, 0x57, 0x33, 0xff, 0x33}),
    native<&Missions::medals_won>(0x502360, "medals won", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    native<&Missions::headquarters>(0x5023b0, "headquarters", {0x51, 0xa1, 0x70, 0xc6, 0x57}),
    native<&Missions::level_for>(0x502430, "level for giver", {0x8b, 0x44, 0x24, 0x04, 0x83}),
    native<&Missions::choose_from_underworld>(0x5024f0, "choose from underworld", {0x83, 0xec, 0x08, 0xa1, 0x70}),
    native<&Missions::choose_about_business>(0x502610, "choose about business", {0x83, 0xec, 0x14, 0xa1, 0x70}),
    native<&Missions::has_recipe_above>(0x502810, "has recipe above", {0x83, 0xec, 0x08, 0xa1, 0x70}),
    native<&Missions::has_room_above>(0x502890, "has room above", {0x83, 0xec, 0x08, 0xa1, 0x70}),
    native<&Missions::has_menu_above>(0x502910, "has menu above", {0x83, 0xec, 0x08, 0xa1, 0x70}),
    native<&Missions::has_staff_above>(0x502990, "has staff above", {0x83, 0xec, 0x08, 0xa1, 0x70}),
    native<&Missions::no_rating_below>(0x502a10, "no rating below", {0x83, 0xec, 0x08, 0xa1, 0x70}),
    native<&Missions::choose_about_quality>(0x502a90, "choose about quality", {0x53, 0x56, 0x8b, 0xf1, 0x57}),
    native<&Missions::choose_mission>(0x502b80, "choose mission", {0x56, 0x8b, 0xf1, 0x8b, 0x46}),
    native<&Missions::choose_reward>(0x502c50, "choose reward", {0x53, 0x56, 0x57, 0x6a, 0x01}),
    native<&Missions::choose_punishment>(0x502cb0, "choose punishment", {0x56, 0x6a, 0x01, 0x8b, 0xf1}),
    native<&Missions::offer>(0x502ce0, "offer mission", {0x53, 0x56, 0x8b, 0xf1, 0x57}),
    native<&Missions::everybody_came>(0x502eb0, "everybody came", {0x8b, 0x41, 0x48, 0x56, 0x83}),
    native<&Missions::check>(0x502f10, "check mission", {0x8b, 0x44, 0x24, 0x04, 0x53}),
    native<&Missions::check_limit>(0x503180, "check limit of mission", {0x56, 0x8b, 0xf1, 0x57, 0x8a}),
    native<&Missions::note>(0x503250, "note for mission", {0x8a, 0x41, 0x60, 0x84, 0xc0}),
    native<&Missions::forget>(0x503280, "forget mission", {0x32, 0xd2, 0x83, 0xc8, 0xff}),
    native<&Missions::give_reward>(0x5032c0, "give reward", {0x83, 0xec, 0x0c, 0x53, 0x55}),
    native<&Missions::punish>(0x503b20, "punish", {0x83, 0xec, 0x0c, 0x53, 0x55}),
    native<&Missions::count_down>(0x5043f0, "count down effect", {0x8a, 0x44, 0x24, 0x08, 0x8b}),
    native<&Missions::work_hour>(0x504430, "hourly work of missions", {0x56, 0x8b, 0xf1, 0x8b, 0x46}),
};
} // namespace

std::span<const Replacement> missions_functions() { return kFunctions; }
void connect_missions() { sim::set_mission_ports(g_ports); }
void install_missions() { install(missions_functions()); }
} // namespace pc2::port
