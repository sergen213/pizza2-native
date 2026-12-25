#include <atomic>
#include <cstdio>
#include <thread>
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/game.h"
#include "sim/game_ports.h"
#include "sim/game_windows.h"
#include "sim/gui_menu.h"
#include "sim/host.h"
#include "sim/items.h"
#include "sim/lock.h"
#include "sim/map_ports.h"
#include "sim/messages.h"
#include "sim/movement.h"
#include "sim/person.h"
#include "sim/player.h"
#include "sim/recipe.h"
#include "sim/restaurant.h"
#include "sim/rivals.h"
#include "sim/sound.h"
#include "sim/texts.h"
#include "sim/visits.h"
#include "sim/window_events.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
constexpr uint32_t kNapMs = 10;
// A flag that another thread changes.
bool seen(int32_t& flag) { return std::atomic_ref(flag).load() != 0; }
void set(int32_t& flag, int32_t value) { std::atomic_ref(flag).store(value); }

enum class Thread { Windows, ComputerPlayers, Figures };
Thread acting_thread(Game& g) {
    const uint32_t me = host().thread_id();
    return me == g.rivals()->thread() ? Thread::ComputerPlayers : me == window_ports().menu().thread ? Thread::Windows : Thread::Figures;
}
void tell_of_celebrity(Restaurant& r) {
    char text[256];
    std::snprintf(text, sizeof text, texts()[59], r.name());
    game().messages().tell(-1, MessageKind::General, 4, 1, r.building().get(), false, texts()[60], text);
}
} // namespace

void Game::lock(bool also_planning) {
    GamePorts& ports = game_ports();
    const auto let_others_in = [&] {
        rivals_lock().leave();
        ports.sleep(kNapMs);
        rivals_lock().enter();
    };
    // Waits for somebody's work, unless he waits for this lock himself.
    const auto wait_for = [&](int32_t& work, int32_t& waits) {
        while (seen(work)) {
            ports.sleep(kNapMs);
            if (seen(waits)) break;
        }
    };
    const auto players_work = [&] { return seen(rivals_act()) || (also_planning && seen(rivals()->is_thinking())); };
    switch (acting_thread(*this)) {
    case Thread::ComputerPlayers:
        set(rivals_wait(), 1);
        rivals_lock().enter();
        wait_for(windows_act(), windows_wait());
        wait_for(figures_act(), figures_wait());
        set(rivals_wait(), 0);
        break;
    case Thread::Windows:
        set(windows_wait(), 1);
        rivals_lock().enter();
        wait_for(figures_act(), figures_wait());
        while (players_work()) seen(rivals_wait()) ? let_others_in() : std::this_thread::yield();
        set(windows_wait(), 0);
        break;
    case Thread::Figures:
        set(figures_wait(), 1);
        rivals_lock().enter();
        while (players_work() || seen(windows_act())) seen(rivals_wait()) || seen(windows_wait()) ? let_others_in() : std::this_thread::yield();
        set(figures_wait(), 0);
        break;
    }
}
void Game::unlock() {
    loading() = 0;
    rivals_lock().leave();
}

void Game::pause() {
    paused() = 1;
    if (acting_thread(*this) != Thread::ComputerPlayers) {
        set(windows_wait(), 1);
        if (rivals()) rivals()->stop_thinking();
        set(windows_wait(), 0);
    }
    if (clock_object()) clock().pause();
    show_time(*this, nullptr);
}
void Game::resume() {
    if (!paused()) return;
    if (acting_thread(*this) != Thread::ComputerPlayers && rivals()) rivals()->go_on_thinking();
    if (clock_object()) clock().resume();
    map_ports().library().restart_clocks();
    paused() = 0;
    field<int32_t>(0x150c) = 1;
    show_time(*this, nullptr);
}

void Game::step(int32_t& phase) {
    constexpr int32_t kPhases = 5;
    if (paused()) return;
    {
        const Locked l(rivals_lock());
        figures_act() = 1;
    }
    {
        const Locked l(figures_lock());
        move_people(*this, phase);
        ++ticks_of_slot();
        if (phase == 0) move_cars(*this);
        window_ports().sound().tick(clock().hour, clock().shown_step * 5);
    }
    figures_act() = 0;
    phase = phase + 1 < kPhases ? phase + 1 : 0;
}

void Game::end_hour() {
    const int32_t hour = clock().hour, quarter = clock().shown_quarter, year = clock().year;
    lock(false);
    ++clock().total_hours;
    for (int32_t i = 0, n = staff().count; i < n; ++i) if (Employee* const e = staff().at<Employee>(i)) e->pass_hour();
    for (int32_t i = 0, n = cities().count; i < n; ++i) if (City* const c = cities().at<City>(i)) c->work_hour(hour);
    for (int32_t i = 0; i < kCompanies; ++i) if (player(i)) player(i)->pass_hour(hour);
    for (int32_t i = 0; i < kCompanies; ++i) if (company(i)) company(i)->work_hour(hour, quarter, year);
    for (int32_t i = people().count - 1; i >= 0; --i) {
        Person* const p = people().at<Person>(i);
        if (!p || !can_be_deleted(*p)) continue;
        if (Employee* const e = staff().at<Employee>(p->employee())) {
            staff().remove_item(address_of(e));
            host().destroy(e);
        }
        played_city().strike_off(*p);
        people().remove_item(address_of(p));
        p->id() = -1;
        if (shown_person().get() == p) {
            shown_person() = nullptr;
            field<int32_t>(0x2da8) = 1;
            tell_window(main_window(), kPersonIsGone);
        }
        host().destroy(p);
    }
    rivals()->remove_unused_recipes();
    if (hour == 0) end_day(quarter == 0);
    tell_window(page(), kHourHasPassed);
    tell_window(main_window(), kHourHasPassed);
    if (hour % 3 == 0) ticks_of_slot() = 0;
    unlock();
    clock().resume();
}
void Game::end_day(bool year_ends) {
    const auto each_company = [&](auto work) { for (int32_t i = 0; i < kCompanies; ++i) if (company(i)) work(*company(i)); };
    each_company([](Company& c) { c.open_account(); });
    for (int32_t i = 0, n = staff().count; i < n; ++i) if (Employee* const e = staff().at<Employee>(i)) e->record_quarter();
    for (int32_t i = 0, n = cities().count; i < n; ++i) if (City* const c = cities().at<City>(i)) c->work_day(year_ends);
    each_company([&](Company& c) { c.close_quarter(year_ends); });
    each_company([](Company& c) { c.add_score(); });
    send_celebrities();
    tell_window(page(), kDayHasPassed);
}
void Game::send_celebrities() {
    for (Person* p : items<Person>(people())) {
        switch (p->role()) {
        case Role::CelebrityGuest: {                                            // comes to the user when a mission asked for it
            if (missions().expected_visitors() == 0) break;
            if (!p->inside()) {
                List& houses = company(own_company())->restaurants();
                if (!houses.count) break;
                Restaurant* const r = houses.at<Restaurant>(int32_t(random().in_range(0, houses.count - 1)));
                if (r) p->go_to(*r->building(), Errand::Visit);
            }
            --missions().expected_visitors();
            break;
        }
        case Role::Celebrity: {                                                 // every third one, with the taste of big shots
            if (random().in_range(0, 2) != 0 || p->inside()) break;
            Restaurant* const r = best_restaurant(guest_group::BigShots);
            if (!r || !r->building()) break;
            p->go_to(*r->building(), Errand::Visit);
            if (r->company() == own_player_company()) {
                tell_of_celebrity(*r);
                for (const Mission m : {Mission::PoisonCelebrity, Mission::CelebrityComes}) missions().note(m);
            }
            break;
        }
        case Role::FatMan: {
            if (p->inside()) break;
            Restaurant* const r = best_restaurant(kAll);
            if (r && r->building()) p->go_to(*r->building(), Errand::Visit);
            break;
        }
        default: break;
        }
    }
}
} // namespace pc2::sim
