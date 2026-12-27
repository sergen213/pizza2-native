// Memory and class tables for src/sim, and the installation of all parts.
#include "sim/host.h"
#include <chrono>
#include <deque>
#include <mutex>
#include <utility>
#include "port/drawing.h"
#include "port/map.h"
#include "port/port.h"
#include "port/recipes.h"
#include "port/rivals.h"
#include "port/start.h"
#include "port/screen.h"
#include "runtime/guest.h"
#include "sim/game.h"
#include "sim/lock.h"
#include "win32/internal.h"

namespace pc2::port {
using namespace guest;
namespace {
// Memory comes from the original's own C library, so that either side can free what the other allocated. The state of the
// random numbers is the library's too: both sides draw from one sequence.
constexpr addr kNew = 0x54e221, kDelete = 0x54dd78, kThreadData = 0x552398, kRandomState = 0x14, kListLock = 0x579af0;

struct GameHost final : sim::Host {
    void* allocate(uint32_t bytes) override { return ptr(call(kNew, {bytes})); }
    void release(void* p) override { call(kDelete, {to_guest(p)}); }
    void destroy(void* object) override { if (object) thiscall(ref<addr>(ref<addr>(to_guest(object))), to_guest(object), {1}); }
    void release_forgotten(void* p) override { if (!has_program()) release_later(p); }
    void release_later(void* p) override {
        using Clock = std::chrono::steady_clock;
        if (has_program()) return release(p);                   // as the original: comparisons look at the memory that is in use
        static std::mutex& mutex = *new std::mutex;             // never destroyed: threads of the game may outlive main()
        static auto& waiting = *new std::deque<std::pair<Clock::time_point, void*>>;
        const std::lock_guard lock(mutex);
        const auto now = Clock::now();
        for (; !waiting.empty() && now - waiting.front().first > std::chrono::seconds(10); waiting.pop_front()) release(waiting.front().second);
        waiting.emplace_back(now, p);
    }
    void create_section(void* section) override { win32::create_critical_section(section); }
    void destroy_section(void* section) override { win32::destroy_critical_section(section); }
    void enter(void* section) override { win32::enter_critical_section(section); }
    void leave(void* section) override { win32::leave_critical_section(section); }
    uint32_t thread_id() override { return current_thread_id(); }
    uint32_t& random_state() override {
        thread_local uint32_t* const state = ptr<uint32_t>(call(kThreadData) + kRandomState);
        return *state;
    }
    uint32_t vtable(sim::Class c) override {
        switch (c) {
        case sim::Class::Player: return 0x55c684;
        case sim::Class::AdCampaign: return 0x55c688;
        case sim::Class::List: return 0x55c2ec;
        case sim::Class::Map: return 0x55c5d4;
        case sim::Class::Restaurant: return 0x55c30c;
        case sim::Class::Furniture: return 0x55c5bc;
        case sim::Class::Topping: return 0x55c4e8;
        case sim::Class::Recipe: return 0x55c698;
        case sim::Class::Warehouse: return 0x55c700;
        case sim::Class::Account: return 0x55c2e0;
        case sim::Class::NameTable: return 0x55c2f4;
        case sim::Class::Employee: return 0x55c4fc;
        case sim::Class::Building: return 0x55c4ec;
        case sim::Class::Car: return 0x55c4f8;
        case sim::Class::City: return 0x55c500;
        case sim::Class::Archives: return 0x55c2f0;
        case sim::Class::Timers: return 0x55c308;
        case sim::Class::ListEntry: return 0x55c2f8;
        case sim::Class::Missions: return 0x55c664;
        case sim::Class::Medal: return 0x55c660;
        case sim::Class::Company: return 0x55c568;
        case sim::Class::Influence: return 0x55c5a4;
        case sim::Class::FurnitureType: return 0x55c5a0;
        case sim::Class::Ingredient: return 0x55c5b8;
        case sim::Class::Person: return 0x55c668;
        case sim::Class::Rivals: return 0x55c618;
        case sim::Class::Goals: return 0x55c5e8;
        case sim::Class::Surface: return 0x55c818;
        case sim::Class::Sprite: return 0x55c82c;
        case sim::Class::Picture: return 0x55c814;
        case sim::Class::ChangedArea: return 0x55c810;
        case sim::Class::AnimationSet: return 0x55c80c;
        case sim::Class::Lock: return 0x55c2e8;
        case sim::Class::SpriteBase: return 0x55c828;
        case sim::Class::SpriteLibrary: return 0x55c5d0;
        case sim::Class::Messages: return 0x55cb40;
        }
        return 0;
    }
    sim::Lock& list_lock() override { return ref<sim::Lock>(kListLock); }
} g_host;
} // namespace

void install_host() {
    sim::set_host(g_host);
    set_system_ports();         // native parts call each other, whichever of them are installed
    connect_texts();
    connect_boxes();
    sim::set_drawing_ports(drawing_ports());
    connect_restaurant();
    connect_city();
    sim::set_map_ports(map_ports());
    connect_toolkit();
    connect_sound();
    connect_screen_parts();
    connect_screen();
    connect_start();
    connect_players();
    connect_views();
    connect_branch_views();
    connect_town_views();
    connect_object_views();
    connect_menu_views();
    sim::set_game_slot(ptr<sim::Ptr<sim::Game>>(0x57c670));
    install_company_ports();
    install_rivals_ports();
}
void install() {
    install_texts();
    install_city_screen();
    install_random();
    install_clock();
    install_restaurant();
    install_windows();
    install_map();
    install_drawing();
    install_recipes();
    install_company();
    install_toolkit();
    install_screen();
    install_views();
    install_branch_views();
    install_town_views();
    install_object_views();
    install_start();
    install_menu_views();
    install_sound();
    install_films();
    install_screen_parts();
    install_city();
    install_people();
    install_players();
    install_goals();
    install_rivals();
    install_missions();
}
} // namespace pc2::port
