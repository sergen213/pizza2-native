// The computer players.
#include "port/rivals.h"
#include "core/log.h"
#include "port/guest_io.h"
#include "port/port.h"
#include "port/recipes.h"
#include "port/system.h"
#include "runtime/internal.h"
#include "sim/furnishing.h"
#include "sim/game.h"
#include "sim/rival_ports.h"
#include "sim/rivals.h"

namespace pc2::port {
using namespace guest;
namespace {
using namespace sim;
constexpr addr kGame = 0x57c670, kSleep = 0x55c08c, kWait = 0x55c090, kQuitEvent = 0x57c0d8, kThread = 0x4f6da0, kBeginThread = 0x54f167;

struct Ports final : RivalPorts {
    uint32_t game_ms() override { return port::game_ms(); }
    void wait_game_ms(uint32_t ms) override { port::wait_game_ms(ref<uint32_t>(kQuitEvent), ms); }
    void sleep(uint32_t ms) override { system_call(kSleep, {ms}); }
    bool program_ends() override { return system_call(kWait, {ref<addr>(kQuitEvent), 0}) == 0; }
    void start_thread(Rivals& r) override { call(kBeginThread, {kThread, 0, to_guest(&r)}); }
    void thread_hangs(int32_t position) override { log::warn(log::Cat::App, "the thread of the computer players does not end; position {}", position); }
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
    native<&Rivals::start_game>           (0x4f6e70, "start_game",            {0x83, 0xec, 0x08, 0x8b, 0x15}),
    native<&Rivals::find_companies>       (0x4f6fb0, "find_companies",        {0x53, 0x56, 0x57, 0x33, 0xdb}),
    native<&Rivals::stop_thinking>        (0x4f7020, "stop_thinking",         {0x53, 0x56, 0x57, 0x8b, 0xf1}),
    native<&Rivals::go_on_thinking>       (0x4f7080, "go_on_thinking",        {0xc7, 0x41, 0x08, 0x00, 0x00}),
    native<&Rivals::run>                  (0x4f7090, "run",                   {0x83, 0xec, 0x18, 0x53, 0x55}),
    native<&Rivals::favourite_style>      (0x4f7320, "favourite_style",       {0x81, 0xec, 0x24, 0x01, 0x00}),
    native<&Rivals::open_restaurant>      (0x4f7420, "open_restaurant",       {0x6a, 0xff, 0x68, 0xcb, 0xa0}),
    native<&Rivals::open_warehouse>       (0x4f7710, "open_warehouse",        {0x6a, 0xff, 0x68, 0xeb, 0xa0}),
    native<&Rivals::change>               (0x4f78e0, "change",                {0x56, 0x8b, 0x74, 0x24, 0x0c}),
    native<&Rivals::give_up_worst>        (0x4f7920, "give_up_worst",         {0x83, 0xec, 0x20, 0x53, 0x8b}),
    native<&Rivals::count_guests_nearby>  (0x4f7a00, "count_guests_nearby",   {0x53, 0x8b, 0x5c, 0x24, 0x0c}),
    native<&Rivals::daily_costs>          (0x4f7a50, "daily_costs",           {0x83, 0xec, 0x14, 0x8b, 0x44}),
    native<&Rivals::dismiss_all>          (0x4f7b50, "dismiss_all",           {0x53, 0x8b, 0x5c, 0x24, 0x08}),
    native<&Rivals::last_profits>         (0x4f7b90, "last_profits",          {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    native<&Rivals::improve_staff>        (0x4f7c30, "improve_staff",         {0x53, 0x55, 0x56, 0x8b, 0x74}),
    native<&Rivals::find_applicants>      (0x4f7cb0, "find_applicants",       {0x83, 0xec, 0x08, 0x53, 0x8b}),
    native<&Rivals::hire_best>            (0x4f7dd0, "hire_best",             {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    native<&Rivals::hire_guard>           (0x4f7e80, "hire_guard",            {0x8b, 0x0d, 0x70, 0xc6, 0x57}),
    native<&Rivals::buy_restaurant>       (0x4f7ed0, "buy_restaurant",        {0x83, 0xec, 0x58, 0x8b, 0x44}),
    native<&Rivals::best_restaurant_site> (0x4f8240, "best_restaurant_site",  {0x83, 0xec, 0x34, 0x8b, 0x44}),
    native<&Rivals::best_police_site>     (0x4f8510, "best_police_site",      {0x55, 0x8b, 0xec, 0x83, 0xe4}),
    native<&Rivals::random_police_site>   (0x4f8710, "random_police_site",    {0x83, 0xec, 0x24, 0x53, 0x55}),
    native<&Rivals::cheapest_site>        (0x4f88c0, "cheapest_site",         {0x83, 0xec, 0x1c, 0x8b, 0x4c}),
    native<&Rivals::cheapest_warehouse>   (0x4f89d0, "cheapest_warehouse",    {0x83, 0xec, 0x14, 0x8b, 0x4c}),
    native<&Rivals::give_first_restaurant>(0x4f8a80, "give_first_restaurant", {0x83, 0xec, 0x10, 0x53, 0x8b}),
    native<&Rivals::bribe_mayor>          (0x4f8bf0, "bribe_mayor",           {0x83, 0xec, 0x20, 0x53, 0x55}),
    native<&Rivals::plan_shifts>          (0x4f8d40, "plan_shifts",           {0x6a, 0xff, 0x68, 0x08, 0xa1}),
    native<&Rivals::furnish>              (0x4fb660, "furnish",               {0xb8, 0x34, 0x19, 0x00, 0x00}),
    {0x4fba90, "map_position", {0x83, 0xec, 0x0c, 0x8d, 0x44}, position_on_map, 20, true},
    native<describe_room>                 (0x4fbae0, "describe_room",         {0x83, 0xec, 0x4c, 0xba, 0x50}),
    native<&Rivals::invent_recipe>        (0x4fc0f0, "invent_recipe",         {0x64, 0xa1, 0x00, 0x00, 0x00}),
    native<&Rivals::invent_missing_recipe>(0x4fc290, "invent_missing_recipe", {0x64, 0xa1, 0x00, 0x00, 0x00}),
    native<&Rivals::choose_menu>          (0x4fc3b0, "choose_menu",           {0x8b, 0x44, 0x24, 0x04, 0x55}),
    native<&Rivals::review_menu>          (0x4fc470, "review_menu",           {0x8b, 0x44, 0x24, 0x04, 0x53}),
    native<&Rivals::remove_unused_recipes>(0x4fc560, "remove_unused_recipes", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    native<&Rivals::review_menu_daily>    (0x4fc5f0, "review_menu_daily",     {0x56, 0x8b, 0xf1, 0x8b, 0x0d}),
    native<&Rivals::check_restaurants>    (0x4fc630, "check_restaurants",     {0x51, 0x53, 0x8b, 0x5c, 0x24}),
    native<&Rivals::step_aside>           (0x4fc7a0, "step_aside",            {0x56, 0x8b, 0xf1, 0xff, 0x15}),
    native<&Rivals::enlarge_if_worthwhile>(0x4fc7d0, "enlarge_if_worthwhile", {0x83, 0xec, 0x2c, 0x53, 0x56}),
    native<&Rivals::give_up>              (0x4fc990, "give_up",               {0x8b, 0x44, 0x24, 0x08, 0x55}),
    native<&Rivals::close_down>           (0x4fca30, "close_down",            {0x51, 0x53, 0x8b, 0x5c, 0x24}),
    native<&Rivals::anger_by_loss>        (0x4fcc00, "anger_by_loss",         {0x56, 0x8b, 0x74, 0x24, 0x08}),
    native<&Rivals::change_anger>         (0x4fcc30, "change_anger",          {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    native<&Rivals::choose_music>         (0x4fccb0, "choose_music",          {0x83, 0xec, 0x48, 0x53, 0x8b}),
    native<&Rivals::check_headquarters>   (0x4fce20, "check_headquarters",    {0x83, 0xec, 0x1c, 0x8b, 0x44}),
    native<&Rivals::give_headquarters>    (0x4fd0a0, "give_headquarters",     {0x55, 0x56, 0x8b, 0x74, 0x24}),
    native<&Rivals::build_headquarters>   (0x4fd0f0, "build_headquarters",    {0x8b, 0x0d, 0x70, 0xc6, 0x57}),
    native<&Rivals::check_stores>         (0x4fd190, "check_stores",          {0x83, 0xec, 0x10, 0x53, 0x8b}),
    native<&Rivals::supply>               (0x4fd310, "supply",                {0x83, 0xec, 0x10, 0x8b, 0x44}),
    native<&Rivals::fight_vermin>         (0x4fd520, "fight_vermin",          {0x83, 0xec, 0x0c, 0x53, 0x56}),
    native<&Rivals::annoy>                (0x4fd610, "annoy",                 {0x51, 0x53, 0x55, 0x8b, 0xd9}),
    native<&Rivals::send_courier>         (0x4fd9b0, "send_courier",          {0x51, 0x53, 0x55, 0x56, 0x8b}),
    {0x4fdb20, "order_inspection", {0x51, 0x53, 0x55, 0x56, 0x57}, inspect_if_bad, 12, true},
    {0x4fdbe0, "choose_victim",    {0x81, 0xec, 0xd0, 0x00, 0x00}, choose_victim, 8, true},
    native<static_cast<int32_t (Rivals::*)(Company&, Restaurant&, int32_t)>(&Rivals::order_inspection)>(0x4fdcf0, "order_inspection",
    {0x83, 0xec, 0x0c, 0x53, 0x55}),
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
