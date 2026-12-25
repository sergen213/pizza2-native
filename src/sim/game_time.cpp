#include <atomic>
#include <thread>
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/game.h"
#include "sim/game_ports.h"
#include "sim/items.h"
#include "sim/lock.h"
#include "sim/person.h"
#include "sim/movement.h"
#include "sim/player.h"
#include "sim/recipe.h"
#include "sim/restaurant.h"
#include "sim/rivals.h"
#include "sim/visits.h"

namespace pc2::sim {
namespace {
constexpr uint32_t kNapMs = 10;
// A flag that another thread changes.
bool seen(int32_t& flag) { return std::atomic_ref(flag).load() != 0; }
void set(int32_t& flag, int32_t value) { std::atomic_ref(flag).store(value); }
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
    switch (ports.thread()) {
    case GamePorts::Thread::ComputerPlayers:
        set(rivals_wait(), 1);
        rivals_lock().enter();
        wait_for(windows_act(), windows_wait());
        wait_for(figures_act(), figures_wait());
        set(rivals_wait(), 0);
        break;
    case GamePorts::Thread::Windows:
        set(windows_wait(), 1);
        rivals_lock().enter();
        wait_for(figures_act(), figures_wait());
        while (players_work()) seen(rivals_wait()) ? let_others_in() : std::this_thread::yield();
        set(windows_wait(), 0);
        break;
    case GamePorts::Thread::Figures:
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
    GamePorts& ports = game_ports();
    paused() = 1;
    if (ports.thread() != GamePorts::Thread::ComputerPlayers) {
        set(windows_wait(), 1);
        if (rivals()) rivals()->stop_thinking();
        set(windows_wait(), 0);
    }
    if (clock_object()) clock().pause();
    ports.show_clock();
}
void Game::resume() {
    if (!paused()) return;
    GamePorts& ports = game_ports();
    if (ports.thread() != GamePorts::Thread::ComputerPlayers && rivals()) rivals()->go_on_thinking();
    if (clock_object()) clock().resume();
    ports.restart_figures();
    paused() = 0;
    field<int32_t>(0x150c) = 1;
    ports.show_clock();
}

void Game::step(int32_t& phase) {
    constexpr int32_t kPhases = 5;
    if (paused()) return;
    GamePorts& ports = game_ports();
    {
        const Locked l(rivals_lock());
        figures_act() = 1;
    }
    {
        const Locked l(figures_lock());
        move_people(*this, phase);
        ++ticks_of_slot();
        if (phase == 0) move_cars(*this);
        ports.play_sounds_of(clock().hour, clock().shown_step * 5);
    }
    figures_act() = 0;
    phase = phase + 1 < kPhases ? phase + 1 : 0;
}

void Game::end_hour() {
    GamePorts& ports = game_ports();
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
            ports.destroy(e);
        }
        ports.strike_off(played_city(), *p);
        people().remove_item(address_of(p));
        p->id() = -1;
        if (shown_person().get() == p) {
            shown_person() = nullptr;
            field<int32_t>(0x2da8) = 1;
            ports.notify(GamePorts::Notice::PersonGone);
        }
        ports.destroy(p);
    }
    rivals()->remove_unused_recipes();
    if (hour == 0) end_day(quarter == 0);
    ports.notify(GamePorts::Notice::HourPassed);
    if (hour % 3 == 0) ticks_of_slot() = 0;
    unlock();
    clock().resume();
}
void Game::end_day(bool year_ends) {
    GamePorts& ports = game_ports();
    const auto each_company = [&](auto work) { for (int32_t i = 0; i < kCompanies; ++i) if (company(i)) work(*company(i)); };
    each_company([](Company& c) { c.open_account(); });
    for (int32_t i = 0, n = staff().count; i < n; ++i) if (Employee* const e = staff().at<Employee>(i)) e->record_quarter();
    for (int32_t i = 0, n = cities().count; i < n; ++i) if (City* const c = cities().at<City>(i)) c->work_day(year_ends);
    each_company([&](Company& c) { c.close_quarter(year_ends); });
    each_company([](Company& c) { c.add_score(); });
    send_celebrities();
    ports.notify(GamePorts::Notice::DayPassed);
}
void Game::send_celebrities() {
    GamePorts& ports = game_ports();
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
                ports.celebrity_visits_user(*r);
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
