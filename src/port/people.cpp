// People.
#include "port/guest_io.h"
#include "port/internal.h"
#include "port/port.h"
#include "port/replacement.h"
#include "runtime/internal.h"
#include "sim/duties.h"
#include "sim/fights.h"
#include "sim/meals.h"
#include "sim/people_internal.h"
#include "sim/visits.h"

namespace pc2::port {
using namespace guest;
namespace {
using namespace sim;
addr at(const void* p) { return to_guest(p); }
template <class T> T* object(uint32_t a) { return ptr<T>(a); }

Person& self(Call& c) { return ref<Person>(c.r.ecx); }
template <class T> T& arg(Call& c, int i) { return ref<T>(c.args[i]); }

constexpr Replacement kFunctions[] = {
    {0x406e90, "step inside",             {0x56, 0x57, 0x8b, 0x7c, 0x24}, [](Call& c) { step_inside(arg<Person>(c, 0)); }, 4, true},
    {0x40b110, "step of a guest outside", {0x83, 0xec, 0x08, 0x53, 0x55}, [](Call& c) { step_guest_outside(arg<Person>(c, 0), int(c.args[1])); }, 8, true},
    {0x40b400, "step outside",            {0x51, 0x53, 0x55, 0x56, 0x8b}, [](Call& c) { step_outside(arg<Person>(c, 0)); }, 4, true},
    {0x505260, "remove sprite",           {0x56, 0x8b, 0xf1, 0x8b, 0x86}, [](Call& c) { c.r.eax = self(c).remove_figure(); }, 0, true},
    {0x505e00, "is moving",               {0x56, 0x8b, 0xf1, 0x8b, 0x86}, [](Call& c) { c.r.eax = self(c).is_moving(); }, 0, true},
    {0x505e60, "place at node",           {0x57, 0x8b, 0xb9, 0xc8, 0x00}, [](Call& c) { self(c).place_at(object<Node>(c.args[1])); }, 8, true},
    {0x505eb0, "place at point",          {0x8b, 0x91, 0xc8, 0x00, 0x00}, [](Call& c) { self(c).place_at(Point{int(c.args[1]), int(c.args[2])}); }, 12, true},
    {0x505ef0, "position on the map",     {0x8b, 0x81, 0xc8, 0x00, 0x00}, [](Call& c) {
        if (!self(c).figure()) return;
        const Point p = self(c).position();
        arg<int32_t>(c, 1) = p.x + kFeet.x;
        arg<int32_t>(c, 2) = p.y + kFeet.y;
    }, 12, true},
    {0x506330, "make plan",                    {0x8b, 0x44, 0x24, 0x04, 0x56}, [](Call& c) { self(c).make_plan(int(c.args[0])); }, 4, true},
    {0x506d60, "guest waits",                  {0x53, 0x56, 0x8b, 0xf1, 0x57}, [](Call& c) { guest_waits(self(c), int(c.args[0])); }, 4, true},
    {0x507550, "set bubble",                   {0x56, 0x8b, 0xf1, 0x57, 0x8b}, [](Call& c) { self(c).set_bubble(Bubble(int(c.args[0]))); }, 4, true},
    {0x507a80, "stop walking",                 {0x56, 0x8b, 0xf1, 0x8b, 0x86}, [](Call& c) { self(c).stop_walking(); }, 0, true},
    {0x507c90, "walk about",                   {0xa1, 0x70, 0xc6, 0x57, 0x00}, [](Call& c) { self(c).walk_about(); }, 0, true},
    {0x507e20, "go to building", {0x56, 0x8b, 0xf1, 0x83, 0x7e}, [](Call& c) { self(c).go_to(arg<Building>(c, 1), Errand(int(c.args[0]))); }, 8, true},
    {0x508040, "restart animation",            {0x8b, 0x81, 0xc8, 0x00, 0x00}, [](Call& c) { self(c).restart_animation(); }, 0, true},
    {0x5086e0, "redraw person",                {0xa1, 0x70, 0xc6, 0x57, 0x00}, [](Call& c) { self(c).redraw(); }, 0, true},
    {0x509060, "start motion",                 {0x56, 0x57, 0x8b, 0x7c, 0x24}, [](Call& c) { self(c).start_motion(int32_t(c.args[0])); }, 4, true},
    {0x508070, "show person on the screen",    {0x83, 0xec, 0x08, 0x56, 0x8b}, [](Call& c) { self(c).show_on_screen(); }, 0, true},
    {0x509220, "clear picture above the head", {0x8b, 0x81, 0xc8, 0x00, 0x00}, [](Call& c) { self(c).clear_bubble_picture(); }, 0, true},
    {0x50dbd0, "is dead",                      {0x8b, 0x41, 0x38, 0x83, 0xf8}, [](Call& c) { c.r.eax = self(c).is_dead(); }, 0, true},
    {0x50e4c0, "set gait",                     {0x8b, 0x81, 0xc8, 0x00, 0x00}, [](Call& c) { self(c).set_gait(int32_t(c.args[0])); }, 4, true},
    {0x5090e0, "stop motion",                  {0x56, 0x8b, 0xf1, 0x8b, 0x86}, [](Call& c) { self(c).stop_motion(); }, 0, true},
    {0x509130, "set speed", {0x8b, 0x81, 0xc8, 0x00, 0x00}, [](Call& c) {
        self(c).set_speed(std::bit_cast<double>(uint64_t(c.args[1]) << 32 | c.args[0]));
    }, 8, true},
    {0x509240, "show health",                  {0x56, 0x8b, 0xf1, 0x8b, 0x86}, [](Call& c) { self(c).show_health(); }, 0, true},
    {0x5094a0, "rate restaurant", {0x8b, 0x44, 0x24, 0x04, 0x8b}, [](Call& c) { rate_restaurant(self(c), arg<Restaurant>(c, 0), int(c.args[1])); }, 8, true},
    {0x509c10, "avoid obstacles",              {0x56, 0x8b, 0xf1, 0x57, 0x8b}, [](Call& c) { self(c).avoid_obstacles(); }, 0, true},
    {0x509cf0, "loses way",                    {0x81, 0xec, 0x24, 0x03, 0x00}, [](Call& c) { c.r.eax = self(c).loses_way(arg<List>(c, 0)); }, 4, true},
    {0x509e20, "tile of person",               {0x83, 0xec, 0x08, 0x56, 0x8b}, [](Call& c) { c.r.eax = at(self(c).cell()); }, 0, true},
    {0x509eb0, "loses exit",                   {0x81, 0xec, 0x24, 0x03, 0x00}, [](Call& c) { c.r.eax = self(c).loses_exit(arg<List>(c, 0)); }, 4, true},
    {0x50a080, "settle in",                    {0x8b, 0x44, 0x24, 0x04, 0x8b}, [](Call& c) { self(c).settle_in(arg<Building>(c, 0)); }, 4, true},
    {0x50a0b0, "move home", {0x8b, 0x44, 0x24, 0x08, 0x56}, [](Call& c) { self(c).move_home(int(c.args[0]), object<Building>(c.args[1])); }, 8, true},
    {0x50ab30, "hide in building",             {0x56, 0x8b, 0xf1, 0x8a, 0x86}, [](Call& c) { self(c).hide_in(object<Building>(c.args[0])); }, 4, true},
    {0x50abc0, "can be deleted",               {0x8b, 0xc1, 0x8b, 0x48, 0x38}, [](Call& c) { c.r.eax = can_be_deleted(self(c)); }, 0, true},
    {0x50ac30, "show strength",                {0x51, 0x56, 0x8b, 0xf1, 0x8b}, [](Call& c) { self(c).show_strength(); }, 0, true},
    {0x50ad00, "clear plate",                  {0x53, 0x56, 0x8b, 0xf1, 0x33}, [](Call& c) { c.r.eax = at(clear_plate(self(c))); }, 0, true},
    {0x50b5e0, "send official",                {0x8a, 0x44, 0x24, 0x10, 0x56}, [](Call& c) {
        send_official(self(c), arg<Restaurant>(c, 0), int(c.args[1]), int(c.args[2]), uint8_t(c.args[3]));
    }, 16, true},
    {0x50b680, "send courier", {0x56, 0x8b, 0xf1, 0x6a, 0x10}, [](Call& c) { send_courier(self(c), arg<Restaurant>(c, 0), Job(int(c.args[1]))); }, 8, true},
    {0x50b6d0, "take weapon",  {0x56, 0x8b, 0xf1, 0x33, 0xc0}, [](Call& c) {
        // The argument is the weapon of a policeman, which he knows himself, or -1.
        self(c).take_weapon();
    }, 4, true},
    {0x50bba0, "is being abducted",           {0x53, 0x8b, 0x99, 0x64, 0x01}, [](Call& c) { c.r.eax = is_being_abducted(self(c)); }, 0, true},
    {0x50bbf0, "return stock",                {0x56, 0x57, 0x8b, 0xf9, 0x83}, [](Call& c) { c.r.eax = self(c).return_stock(arg<Restaurant>(c, 0)); }, 4, true},
    {0x50bc40, "give up job",                 {0x51, 0x53, 0x56, 0x8b, 0xf1}, [](Call& c) { self(c).give_up_job(); }, 0, true},
    {0x50be00, "send bomber to warehouse", {0x56, 0x8b, 0xf1, 0x6a, 0x1d}, [](Call& c) {
        send_bomber(self(c), arg<Building>(c, 0), Job::BlowUpWarehouse);
    }, 4, true},
    {0x50be30, "send bomber to headquarters", {0x56, 0x8b, 0xf1, 0x6a, 0x05}, [](Call& c) {
        send_bomber(self(c), arg<Building>(c, 0), Job::BlowUpHeadquarters);
    }, 4, true},
    {0x50be60, "send to restaurant", {0x8b, 0x44, 0x24, 0x04, 0x56}, [](Call& c) {
        send_to_restaurant(self(c), arg<Restaurant>(c, 0), Job(int(c.args[1])));
    }, 8, true},
    {0x50be90, "send to abduct",              {0x8b, 0x44, 0x24, 0x04, 0x56}, [](Call& c) {
        send_to_restaurant(self(c), arg<Restaurant>(c, 0), Job(int(c.args[1])));
        self(c).victim() = int32_t(c.args[2]);
    }, 12, true},
    {0x50bed0, "send armed", {0x56, 0x8b, 0xf1, 0x6a, 0xff}, [](Call& c) { send_armed(self(c), arg<Restaurant>(c, 0), Job(int(c.args[1]))); }, 8, true},
    {0x50bf00, "send to lie in wait", {0x56, 0x8b, 0xf1, 0x6a, 0xff}, [](Call& c) {
        send_armed(self(c), arg<Restaurant>(c, 0), Job::CollectProtectionMoney);
    }, 4, true},
    {0x50e200, "planned stays",       {0x56, 0x8b, 0x74, 0x24, 0x08}, [](Call& c) { c.r.eax = uint32_t(self(c).planned_stays(arg<Building>(c, 0))); }, 4, true},
    {0x50e2a0, "end shift", {0x8a, 0x44, 0x24, 0x08, 0x56}, [](Call& c) { self(c).end_shift(object<Restaurant>(c.args[0]), uint8_t(c.args[1])); }, 8, true},
    {0x50e4e0, "invite to stadium",   {0x56, 0x8b, 0xf1, 0x8b, 0x46}, [](Call& c) { invite_to_stadium(self(c)); }, 0, true},
    {0x50e520, "end of match",        {0x8b, 0x41, 0x74, 0xc7, 0x81}, [](Call& c) { end_of_match(self(c)); }, 0, true},
    {0x50e550, "staff problem",       {0x53, 0x8b, 0xd9, 0x8b, 0x0d}, [](Call& c) { c.r.eax = uint32_t(staff_problem(self(c))); }, 0, true},
    {0x50e730, "appear at building",  {0x53, 0x56, 0x8b, 0xf1, 0x57}, [](Call& c) { self(c).appear_at(arg<Building>(c, 0), c.args[1]); }, 8, true},
    {0x50e7a0, "is walking",          {0x56, 0x8b, 0xf1, 0x8b, 0x86}, [](Call& c) { c.r.eax = self(c).is_walking(); }, 0, true},
    {0x50e810, "weapon",              {0x8b, 0x81, 0x0c, 0x01, 0x00}, [](Call& c) { c.r.eax = uint32_t(self(c).weapon()); }, 0, true},
    {0x50e850, "set job",             {0xa1, 0x70, 0xc6, 0x57, 0x00}, [](Call& c) { self(c).set_job(Job(int(c.args[0]))); }, 4, true},
    {0x50e890, "set state",           {0xa1, 0x70, 0xc6, 0x57, 0x00}, [](Call& c) { self(c).set_state(State(int(c.args[0]))); }, 4, true},
};
} // namespace

void install_people() {
    install(kFunctions);
}
} // namespace pc2::port
