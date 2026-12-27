// The thread that thinks for the computer players.
#include "sim/rivals.h"
#include "sim/settings.h"
#include <algorithm>
#include "sim/building.h"
#include "sim/city_work_ports.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/rival_mind_state.h"
#include "sim/lock.h"
#include "sim/rival_ports.h"
#include "sim/rounding.h"

namespace pc2::sim {
namespace {
RivalPorts* g_ports;
constexpr int32_t kStartReserve = 50'000;
constexpr double kReserveStep = 1000;           // each time that a poor company gets something
constexpr int32_t kReserveLoss = 250;           // while the company does not need it
} // namespace
void set_rival_ports(RivalPorts& p) { g_ports = &p; }
RivalPorts& rival_ports() { return *g_ports; }

Rival& Rivals::rival_of(Company& c) { return rival(c.player()); }

void Rival::forget_intentions() {
    for (int i = 0; i < kIntentions; ++i) {
        intentions()[i].plan = Plan::None;
        intentions()[i].restaurant = Intention::kNoRestaurant;
    }
}

void Rivals::start_game() {
    minds_of_loaded_game(false);
    forget_minds();
    Game& g = game();
    Player* const user = g.player(g.user()).get();
    for (int32_t i = 0; i < kPlayers; ++i) {
        Rival& r = rival(i);
        Player* const player = g.player(i).get();
        if (!player) { r.exists() = 0; r.is_computer() = 0; continue; }
        std::fill_n(&r.field<uint8_t>(0), Rival::kBytes, 0);
        r.is_computer() = player != user;
        r.annoyance() = Annoyance::None;
        r.annoyance_variant() = -1;
        r.player() = player;
        r.company() = g.company_or_none(player->company());
        r.company_number() = g.company_of(i);
        r.reserve() = kStartReserve;
        const int32_t difficulty = city_work_ports().settings().difficulty;
        r.boldness() = int16_t(random().in_range(difficulty * 6, uint32_t(difficulty * 9)));
        r.forget_intentions();
        r.state() = Plan::Anything;
        r.exists() = 1;
    }
}
void Rivals::find_companies() {
    minds_of_loaded_game(true);
    forget_minds();
    Game& g = game();
    for (int32_t i = 0; i < kPlayers; ++i) {
        Rival& r = rival(i);
        Player* const player = g.player(i).get();
        if (!player) { r.exists() = 0; r.is_computer() = 0; continue; }
        r.player() = player;
        r.company() = g.company_or_none(player->company());
        r.company_number() = g.company_of(i);
    }
}
void Rivals::sleep_at_start() {
    for (int32_t i = 0; i < kPlayers; ++i) if (rival(i).exists()) sleep_for(i, 10 - city_work_ports().settings().difficulty);
}

void Rivals::stop_thinking() {
    constexpr int kMostNaps = 150;
    if (host().thread_id() == thread() || is_paused()) return;
    is_paused() = 0;
    pause_wanted() = 1;
    for (int i = 0; i < kMostNaps; ++i) {
        if (!is_thinking() && !game().rivals_act()) return;
        constexpr uint32_t kNapMs = 50;
        rival_ports().sleep(kNapMs);
        if (is_paused()) return;
    }
}
void Rivals::go_on_thinking() { pause_wanted() = 0; }
void Rivals::step_aside(bool aside) {
    if (host().thread_id() == thread()) game().rivals_act() = !aside;
}

void Rivals::notice_state(int32_t player) {
    constexpr uint16_t kAllAutomatic = 0xff, kMore = 0x100;
    Rival& r = rival(player);
    if (!r.exists()) return;
    r.automatic() = r.company()->automatic();
    r.cash() = truncate(r.company()->money());
    if (uint8_t(r.automatic()) == kAllAutomatic) r.automatic() |= kMore;
}
void Rivals::take_turn(int32_t player) {
    if (mind_takes_turn(player)) return;
    choose_plan(player);
    carry_out(player);
}

namespace {
// Changes of rooms that had to wait for the last guest.
void change_empty_restaurants() {
    Game& g = game();
    for (int32_t i = 0, companies = g.company_count(); i < companies; ++i) {
        Company* const c = g.company_or_none(i);
        if (!c) continue;
        for (int32_t n = c->restaurants().count; n-- > 0;)
            if (Restaurant* const r = c->restaurants().at<Restaurant>(n); r && r->wait_for_empty_room()) game().remove_restaurant(*r);
    }
}
} // namespace

// Ten turns a second, one for each player after the other. The game waits while rivals_act() is set.
void Rivals::run() {
    constexpr int32_t kTurnMs = 100, kPausedMs = 20, kTurnsBetweenChanges = 10;
    enum Position : int32_t { AtRest = 0, Waiting = 1, Done = 2, Changing = 10 };
    RivalPorts& ports = rival_ports();
    host().random_state() = ports.game_ms();
    thread() = host().thread_id();
    has_stopped() = 0;
    const auto turn_begins = [&] {
        const Locked lock(game().rivals_lock());
        game().rivals_act() = 1;
    };
    uint32_t started = ports.game_ms();
    for (int32_t player = 0, turns = 0; !stop_wanted();) {
        position() = AtRest;
        if (pause_wanted()) {
            is_paused() = 1;
            while (!stop_wanted() && pause_wanted()) ports.sleep(kPausedMs);
            is_paused() = 0;
            if (stop_wanted()) break;
        }
        position() = Waiting;
        const int32_t left = int32_t(started - ports.game_ms()) + kTurnMs;
        if (stop_wanted()) break;
        if (left > 0) ports.wait_game_ms(uint32_t(std::min(left, kTurnMs)));
        started = ports.game_ms();
        turn_begins();
        if (!pause_wanted()) {
            if (ports.program_ends() || stop_wanted()) { game().rivals_act() = 0; break; }
            notice_state(player);
            if (rival(player).is_computer() == 1) {
                is_thinking() = 1;
                take_turn(player);
                is_thinking() = 0;
            }
            player = (player + 1) % kPlayers;
            position() = Done;
            if (++turns == kTurnsBetweenChanges) {
                turns = 0;
                position() = Changing;
                change_empty_restaurants();
            }
        }
        game().rivals_act() = 0;
    }
    has_stopped() = 1;
}

void Rivals::restart(Company& c) {
    constexpr int32_t kUsualCash = 50'000;
    Rival& r = rival_of(c);
    c.money() = city_work_ports().settings().companies[r.company_number()].money * kUsualCash / 100;
    r.forget_intentions();
    r.state() = Plan::Anything;
}
// Every hour. The first player's company has no reserve.
void Rivals::give_from_reserve(Company& c) {
    if (c.player() == 0) return;
    int32_t& reserve = rival_of(c).reserve();
    if (reserve < 1) return;
    if (c.money() < 0) {
        const double amount = std::min(double(reserve), kReserveStep);
        change_shared(c.money(), [&](double m) { return m + amount; });
        reserve -= truncate(amount);
    } else reserve = std::max(reserve - kReserveLoss, 0);
}
} // namespace pc2::sim
