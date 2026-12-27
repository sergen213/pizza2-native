// What a window shows can go away while it is open: the restaurant is given up, the employee is shot, the competitor is bankrupt. This opens
// every window of the game in every way it can be opened, lets something go away, and sends everything that can happen in a window. Every
// combination runs in a copy of the process, so that one crash hides no other. One copy works at a time.
//
// PC2_GONE_ALL=1 also presses each button of the window before something goes away; this takes long.
// PC2_GONE_ONLY=text runs only the ways whose name contains it; PC2_GONE_LIST=file writes every single crash there.
#include "every_event.h"
#include "without_program.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <csignal>
#include <cstring>
#include <dlfcn.h>
#include <execinfo.h>
#include <fcntl.h>
#include <fstream>
#include <map>
#include <set>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <ucontext.h>
#include "port/windows.h"
#include "sim/ad_campaign.h"
#include "sim/branch_views.h"
#include "sim/employee.h"
#include "sim/furniture.h"
#include "sim/gui_ports.h"
#include "sim/game_people.h"
#include "sim/game_windows.h"
#include "sim/host.h"
#include "sim/influence.h"
#include "sim/list.h"
#include "sim/lock.h"
#include "sim/menu_windows.h"
#include "sim/messages.h"
#include "sim/missions.h"
#include "sim/new_list.h"
#include "sim/object_windows.h"
#include "sim/page_subjects.h"
#include "sim/program.h"
#include "sim/recipe.h"
#include "sim/view_town_ports.h"
#include "sim/warehouse.h"
#include "sim/window_events.h"
#include "sim/window_ports.h"

using namespace pc2;
using namespace pc2::live;
using sim::AdCampaign;
using sim::Role;
using sim::Warehouse;
using sim::Window;
namespace {
constexpr int kShards = 8, kFrames = 40;
constexpr unsigned kPatience = 5;                           // seconds for one event

sim::Game& g() { return sim::game(); }
sim::City& town() { return g().played_city(); }
gui::MenuSystem& menu() { return sim::window_ports().menu(); }
Company& own() { return *g().company_or_none(g().own_player_company()); }
std::vector<Company*> rivals() {
    std::vector<Company*> all;
    for (int32_t i = 0; i < sim::kCompanies; ++i) if (Company* const c = g().company_or_none(i); c && c != &own()) all.push_back(c);
    return all;
}
std::vector<Company*> companies() {
    std::vector<Company*> all = rivals();
    all.push_back(&own());
    return all;
}
template <class T> std::vector<T*> all_of(sim::List& l) {
    std::vector<T*> all;
    for (int32_t i = 0; i < l.count; ++i) if (T* const t = l.at<T>(i)) all.push_back(t);
    return all;
}

std::vector<gui::Window*> open_windows() {
    std::vector<gui::Window*> all;
    for (int32_t i = 0; i < menu().count; ++i) if (gui::Window* const w = menu().windows[i].get()) all.push_back(w);
    return all;
}

// ---- crashes: every copy writes its own ones into memory that all share -----------------------------------------------------------------------
struct Step {                                               // something that happens in a window
    enum Kind : int32_t { Note, Deliver, Draw, Tick, Key, Wheel, Move, Hour, Figures, Again, View } kind;
    int32_t window;                                         // its number
    WindowNote note;
};
struct Case { int32_t way, press, gone, after_messages; };
struct Crash {
    Case at;
    Step step;
    int32_t signal, is_first, frames, pages_before;         // is_first: nothing else happened between the loss and this
    uintptr_t address;
    void* stack[kFrames];
};
struct Results {
    static constexpr int kRoom = 200'000;
    std::atomic<int> crashes, cases, windows, steps, unfinished;
    std::atomic<int> late, late_crashes, late_equal, late_different;
    std::atomic<int> opened[sim::kWindows];
    Crash list[kRoom];
};
Results* g_results;
struct Now { Crash crash; bool is_expected; } g_now;         // what this copy is doing
constexpr int kCrashed = 99, kWindowClosed = 98;

void on_fault(int signal, siginfo_t* info, void*) {
    if (g_now.is_expected) _exit(kCrashed);
    if (const int at = g_results->crashes.fetch_add(1); at < Results::kRoom) {
        Crash& c = g_results->list[at] = g_now.crash;
        c.signal = signal;
        c.address = signal == SIGALRM ? 0 : reinterpret_cast<uintptr_t>(info->si_addr);
        c.frames = backtrace(c.stack, kFrames);
    }
    _exit(kCrashed);
}
void watch_faults() {
    void* warm[4];
    backtrace(warm, 4);                                     // loads its library now
    struct sigaction action{};
    action.sa_sigaction = on_fault;
    action.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_NODEFER;
    for (const int s : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGTRAP, SIGABRT, SIGALRM}) sigaction(s, &action, nullptr);
}
// A copy shares the place where it reads in the archives with everybody else. It needs its own.
void open_files_again() {
    constexpr int kFirst = 3, kLast = 256;
    for (int fd = kFirst; fd < kLast; ++fd) {
        struct stat s;
        if (fstat(fd, &s) || !S_ISREG(s.st_mode)) continue;
        const off_t at = lseek(fd, 0, SEEK_CUR);
        const int own = open(std::format("/proc/self/fd/{}", fd).c_str(), fcntl(fd, F_GETFL) & O_ACCMODE);
        if (own < 0) continue;
        lseek(own, at, SEEK_SET);
        dup2(own, fd);
        close(own);
    }
}
// Some questions wait for their answer in a loop of their own: the user says yes.
int g_passes = 0;                                           // of that loop since the step began
void answer_like_a_user() {
    constexpr int kThinks = 20;
    constexpr int32_t kYes = 1073;
    if (++g_passes % kThinks == 0 && sim::has_game() && g().dialog()) g().dialog()->notify(kYes, gui::Note::Button, 1);
}
// Runs it in a copy. Returns how the copy ended.
int in_copy(const std::function<void()>& work) {
    const pid_t copy = fork();
    if (!copy) {
        prctl(PR_SET_PDEATHSIG, SIGKILL);                   // no copy outlives the one that made it
        open_files_again();
        alarm(kPatience);
        work();
        _exit(0);
    }
    int status = 0;
    waitpid(copy, &status, 0);
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    ++g_results->unfinished;
    return kCrashed;
}
// Given back memory is filled, and never used again: whoever still looks at it follows an address where nothing can be.
void fill_what_is_freed() {
    constexpr guest::addr kDelete = 0x54dd78;
    constexpr int kNothingIsHere = 0x0d;
    guest::hook(kDelete, "fill freed memory", [](guest::Call& c) {
        if (const guest::addr a = c.args[0]) if (const size_t n = guest::alloc_size(a); n != size_t(-1)) std::memset(guest::ptr(a), kNothingIsHere, n);
    }, 0);
}

// ---- the world: the user has everything that a window can show ----------------------------------------------------------------------------------
void put_poster(Company& c) {
    const auto all = all_of<Building>(town().buildings());
    const auto free = std::ranges::find_if(all, [](Building* p) { return p->type() == BuildingType::Poster && p->company() == -1; });
    if (free == all.end() || !c.restaurants().count) return;
    Building* const b = *free;
    auto* const a = static_cast<AdCampaign*>(sim::host().allocate(AdCampaign::kBytes));
    a->create();
    a->set_kind(AdCampaign::Kind::Poster);
    a->place() = b->place();
    a->restaurant() = c.restaurants().at<Restaurant>(0)->number();
    a->start(1, c.number());
    c.campaigns().add(a);
    town().set_owner(*b, c.number());
    b->influence()->base() = 75;
    town().show_poster(true, *b, c);
}
void build_world() {
    sim::Rivals& builders = *g().rivals();
    own().money() = 5'000'000;
    for (Company* const c : companies()) {
        const auto empty = [](BuildingType t) { return town().random_building(t, nullptr, false); };
        while (c->restaurants().count < 2) {
            Building* const b = empty(BuildingType::EmptyRestaurant);
            if (!b || builders.open_restaurant(town().number(), *b, c->player(), 0, true) < 0) break;
        }
        while (c->warehouses().count < 2) {
            Building* const b = empty(BuildingType::EmptyWarehouse);
            if (!b || builders.open_warehouse(town().number(), *b, c->number(), 0, true) < 0) break;
        }
        if (!c->headquarters()) if (Building* const b = empty(BuildingType::Office)) builders.build_headquarters(c->number(), town(), *b, 3, true);
        if (!c->headquarters()) continue;
        for (const Role role : {Role::Guard, Role::Thug, Role::Gangster, Role::Courier}) for (int i = 0; i < 2; ++i) {
            Person* const p = town().add_people(1, role, 0);
            c->hire(p->id(), role);
        }
        put_poster(*c);
        for (Company* const payer : companies()) c->protects()[payer->number()] = payer != c && payer->number() % 2;
        c->contest_entry() = 0;
        c->prepare_contest_recipe();
    }
    if (!town().contest_hours() && !rivals().empty()) town().start_contest();
    for (const Role role : {Role::Official, Role::FatMan, Role::Policeman, Role::Celebrity, Role::Punk, Role::Guard, Role::Thug, Role::Gangster, Role::Courier, Role::Mayor, Role::Rat, Role::Exterminator})
        town().add_people(1, role, 0);
    if (Building* const b = town().random_building(BuildingType::Residence, nullptr, false)) {
        town().start_work(*b, sim::Work::PoliceStation, -1, BuildingType::Police, sim::building_sprite::kPolice);
        b->hours_of_work() = 1;
        town().work_hour(12);                               // it is ready
    }
    if (Building* const b = town().random_building(BuildingType::Residence, nullptr, false)) town().start_work(*b, sim::Work::Warehouse, own().number(), BuildingType::Warehouse, sim::building_sprite::kWarehouse);
    g().messages().tell(-1, sim::MessageKind::Branch, 1, 2, own().restaurants().at<Restaurant>(0)->building().get(), true, "Title", "Text");
}

// ---- how windows are opened -----------------------------------------------------------------------------------------------------------------
void change_view(int32_t view) {
    g().next_view() = view;
    sim::change_to_next_view(g());
    menu().deliver();
}
struct Way { std::string name; std::function<void()> open; bool with_frame; }; // with_frame: also the events of the screen and its tabs
uint32_t open_page_of_view() {
    switch (g().view()) {
    case sim::Game::HeadquartersView: return sim::open_headquarters_page(g());
    case sim::Game::OfficeView: return sim::open_administration_page(g());
    default: return sim::open_town_page(g(), true);
    }
}
void open_town_page_about(int32_t page, Building* b) {
    change_view(sim::Game::CityView);
    sim::close_page(g());
    g().shown_building() = b;
    g().page_number(sim::Game::CityView) = page;
    menu().show(int32_t(open_page_of_view()));
}
void open_subject(sim::Subject s) {
    change_view(sim::Game::CityView);
    sim::close_page(g());
    g().subject() = int32_t(s);
    g().page_number(sim::Game::CityView) = sim::kSubjectPage;
    menu().show(int32_t(open_page_of_view()));
}
std::string name_of(Company* c) { return !c ? "nobody" : c == &own() ? "own" : "rival"; }

std::vector<Way> ways() {
    std::vector<Way> all;
    const auto add = [&](std::string name, std::function<void()> open, bool with_frame = false) { all.push_back({std::move(name), std::move(open), with_frame}); };
    const auto pages = [&](const char* name, int32_t view, std::initializer_list<int32_t> numbers, std::function<void()> before = [] {}) {
        for (const int32_t n : numbers) add(std::format("{} page {}", name, n), [=] {
            before();
            g().page_number(view) = n;
            change_view(view);
        }, n == *numbers.begin());
    };
    pages("town", sim::Game::CityView, {1, 2, 4, 5, 6});
    pages("headquarters", sim::Game::HeadquartersView, {1, 2, 4, 5, 6, 7, 8, 9, 10}, [] { g().shown_building() = own().headquarters(); });
    pages("administration", sim::Game::OfficeView, {1, 2, 4, 5, 6, 8, 9, 12}, [] { g().shown_building() = town().random_building(BuildingType::Administration, nullptr, false); });
    pages("own restaurant", sim::Game::RestaurantView, {1, 2, 3, 4, 5, 6, 7, 8, 9, 11}, [] { g().shown_restaurant() = own().restaurants().at<Restaurant>(0); });
    if (!rivals().empty()) pages("rival's restaurant", sim::Game::RestaurantView, {1, 2, 3, 4, 5, 6, 7, 8}, [] { g().shown_restaurant() = rivals()[0]->restaurants().at<Restaurant>(0); });
    pages("recipes", sim::Game::PizzaView, {1, 2, 3, 4, 5, 6, 7, 8, 10});
    pages("statistics", sim::Game::StatisticsView, {1, 2, 3, 4, 5});
    for (int32_t topic = 0; topic < 4; ++topic) add(std::format("glossary {}", topic), [=] {
        g().glossary_topic() = topic;
        g().page_number(sim::Game::StatisticsView) = 6;
        change_view(sim::Game::StatisticsView);
    });
    pages("options", sim::Game::SystemView, {1, 2, 3, 4, 5});

    Building* const house = town().random_building(BuildingType::Residence, nullptr, false);
    add("town, build", [=] { open_town_page_about(3, house); });
    add("town, rent", [=] { open_town_page_about(11, town().random_building(BuildingType::EmptyRestaurant, nullptr, false)); });
    if (own().warehouses().count) for (const int32_t page : {7, 8}) add(std::format("town, warehouse page {}", page), [=] { open_town_page_about(page, own().warehouses().at<Warehouse>(0)->building().get()); });

    // What the user can click: one of every kind.
    std::set<std::string> known;
    for (Building* const b : all_of<Building>(town().buildings())) {
        const std::string name = std::format("building of type {}, {}{}", int32_t(b->type()), name_of(g().company_or_none(b->company())), b->hours_of_work() ? ", in work" : "");
        if (known.insert(name).second) add(name, [=] {
            change_view(sim::Game::CityView);
            sim::show_subject(g(), b, nullptr, nullptr, true);
        });
    }
    for (Person* const p : all_of<Person>(g().people())) {
        sim::Employee* const e = p->role() >= Role::JobSeeker && p->role() <= Role::ErrandBoy ? g().staff().at<sim::Employee>(p->employee()) : nullptr;
        const std::string name = std::format("person of role {}, {}{}", int32_t(p->role()), name_of(g().company_or_none(e ? e->company() : p->is_fighter() || p->is(Role::Courier) ? p->hired_by() : -1)), p->inside() ? ", inside" : "");
        if ((p->is(Role::Gangster) || p->is(Role::Thug) || p->is(Role::Courier)) && p->hired_by() < 0) continue;  // they are in prison, where nobody can click them
        if (p->role() <= Role::FlyerBoy && !p->is_dead() && known.insert(name).second) add(name, [=] {
            if (p->inside()) {
                g().shown_restaurant() = g().restaurant_in(*p->pizzeria());
                change_view(sim::Game::RestaurantView);
            } else change_view(sim::Game::CityView);
            sim::show_subject(g(), nullptr, p, nullptr, true);
        });
    }
    for (Restaurant* const r : all_of<Restaurant>(own().restaurants())) for (sim::Furniture* const f : all_of<sim::Furniture>(r->furniture())) {
        const std::string name = std::format("furniture of kind {}", f->kind());
        if (known.insert(name).second) add(name, [=] {
            g().shown_restaurant() = r;
            g().page_number(sim::Game::RestaurantView) = 3;
            change_view(sim::Game::RestaurantView);
            sim::show_subject(g(), nullptr, nullptr, f, true);
        });
    }
    add("stock", [] {
        g().shown_restaurant() = own().restaurants().at<Restaurant>(0);
        g().page_number(sim::Game::RestaurantView) = 1;
        change_view(sim::Game::RestaurantView);
        sim::close_page(g());
        g().subject() = int32_t(sim::Subject::Stock);
        g().page_number(sim::Game::RestaurantView) = sim::kSubjectPage;
        menu().show(int32_t(sim::open_restaurant_page(g())));
    });
    add("crime", [] {
        g().shown_building() = rivals()[0]->restaurants().at<Restaurant>(0)->building();
        open_subject(sim::Subject::Crime);
    });

    // Dialogs. The owner is the page of the town.
    const auto dialog = [&](const char* name, std::function<void()> open) { add(name, [=] { change_view(sim::Game::CityView); open(); }); };
    dialog("message", [] { sim::show_message(g(), sim::kNoAnswer, "Title", "Text", nullptr); });
    dialog("question", [] { sim::ask(g(), sim::kNoAnswer, "Title", "Text", sim::kNoAnswer, nullptr, -1, false); });
    dialog("question about a letter", [] { sim::open_letter(g(), 1, all_of<sim::Message>(g().messages().all()).back()->element); });
    dialog("help", [] { sim::show_help(g(), sim::kNoAnswer, "In_lager ausbauen.txt", "Title", nullptr); });
    const auto lines = [] {
        sim::List* const l = sim::new_list();
        for (uint32_t i = 0; i < 20; ++i) sim::add_line(*l, "Line", i);
        return l;
    };
    dialog("list", [=] { sim::choose_from_list(g(), sim::kNoAnswer, "Title", "Subtitle", lines(), 0, nullptr); });
    dialog("list of towns", [=] { sim::choose_town(g(), sim::kNoAnswer, "Title", "Text", lines(), 0, nullptr); });
    dialog("line of text", [] { sim::ask_for_text(g(), false, sim::kNoAnswer, "Title", "Text", "Value", sim::kNoAnswer, nullptr, 0); });
    dialog("computer players", [] { sim::show_player_status(g()); });
    dialog("failure", [] { sim::show_failure(g(), "Text", "Title"); });
    dialog("search", [] { sim::ask_for_person(g()); });
    dialog("tutorial", [] {
        g().player(0)->tasks()->tutorial_step() = 0;
        sim::show_tutorial(g(), true);
        g().page() = g().tutorial();
    });
    dialog("offer of a mission", [] {
        sim::Missions& m = g().missions();
        m.mission() = sim::Mission::BuildRestaurant;
        m.reward() = sim::Reward::CheapExtension;
        m.hours_left() = 10;
        sim::Messages& letters = g().messages();
        letters.tell(-1, sim::MessageKind::Mission, -1, -1, nullptr, true, "Title", "Text");
        sim::open_letter(g(), 1, all_of<sim::Message>(letters.all()).back()->element);
    });
    return all;
}
// The end of a game, and what lies between two missions.
std::vector<Way> ways_after_a_game() {
    std::vector<Way> all;
    constexpr sim::GameEnd kEnds[] = {sim::GameEnd::Quit, sim::GameEnd::GivenUp, sim::GameEnd::MissionWon, sim::GameEnd::FreeGameWon, sim::GameEnd::FreeGameLost, sim::GameEnd::MissionLost};
    constexpr int32_t kPoints = 9, kCurves = 11, kBriefing = 22, kLoading = 25;
    for (const sim::GameEnd end : kEnds) for (const int32_t view : {kPoints, kCurves, kBriefing, kLoading}) all.push_back({std::format("end {}, view {}", int32_t(end), view), [=] {
        sim::menu_ports().game_end() = end;
        change_view(view);
        g().page() = g().main_window();
    }, false});
    return all;
}
// The main menu. These cannot be opened in another way.
std::vector<Way> ways_of_the_menu() {
    std::vector<Way> all;
    for (const auto& [name, page] : {std::pair{"menu", sim::MenuPage::Main}, {"campaigns", sim::MenuPage::Campaigns}, {"free game", sim::MenuPage::FreeGame}, {"saved games", sim::MenuPage::LoadGame},
            {"options of the menu", sim::MenuPage::Options}, {"character", sim::MenuPage::Character}})
        all.push_back({name, [=] { menu().show(sim::open_menu_page(page)->number); }, false});
    return all;
}

// ---- what goes away -----------------------------------------------------------------------------------------------------------------------------
struct Loss { const char* name; std::function<bool()> happen; };    // false: there is nothing to lose
bool close_down(Restaurant* r, bool blown_up = false) {
    if (!r) return false;
    for (Person* const p : all_of<Person>(g().people())) if (p->inside() && p->map() == r->map()) p->leave_restaurant();     // the game waits until everybody has left
    if (blown_up) r->pending_change() = Restaurant::BlowUp;
    g().remove_restaurant(*r);
    return true;
}
Restaurant* shown_restaurant() {
    if (Building* const b = g().shown_building().get()) return b->type() == BuildingType::Restaurant ? g().restaurant_in(*b) : nullptr;
    return g().shown_restaurant().get();
}
bool close_all(Company& c) {
    const bool any = c.restaurants().live;
    for (Restaurant* const r : all_of<Restaurant>(c.restaurants())) close_down(r);
    return any;
}
bool lose_warehouses(Company& c) {
    const bool any = c.warehouses().live;
    for (Warehouse* const w : all_of<Warehouse>(c.warehouses())) g().remove_warehouse(*w);
    return any;
}
bool for_rivals(bool (*lose)(Company&)) {
    bool any = false;
    for (Company* const c : rivals()) any |= lose(*c);
    return any;
}
bool dismiss_everybody(Restaurant& r) {
    const auto shifts = all_of<sim::Shift>(r.staff());
    for (sim::Shift* const s : shifts) r.dismiss(s, 0);
    return !shifts.empty();
}
void move_figures(int steps) { for (int32_t phase = 0; steps > 0; --steps) g().step(phase); }
bool take_posters_down(Company& c) {                        // the other campaigns end with their restaurants or never
    bool any = false;
    for (AdCampaign* const a : all_of<AdCampaign>(c.campaigns())) if (a->kind() == AdCampaign::Kind::Poster) {
        c.stop_advertising(a, true);
        any = true;
    }
    return any;
}
bool build_there(Building* b) {                             // a competitor
    if (!b || b->company() != -1 || b->type() > BuildingType::OtherResidence || b->hours_of_work() || rivals().empty()) return false;
    town().start_work(*b, sim::Work::Warehouse, rivals()[0]->number(), BuildingType::Warehouse, sim::building_sprite::kWarehouse);
    return true;
}
Person* shown_person() { return g().shown_person().get(); }
bool is_employee(Person& p) { return p.role() >= Role::JobSeeker && p.role() <= Role::ErrandBoy; }     // they are abducted, but nobody shoots them

const std::vector<Loss>& losses() {
    static const std::vector<Loss> all = {
        {"nothing", [] { return true; }},                   // the windows as they always are
        {"nothing is chosen", [] {
            g().shown_building() = nullptr;
            g().shown_person() = nullptr;
            g().shown_furniture() = nullptr;
            return true;
        }},
        {"the shown restaurant", [] { return close_down(shown_restaurant()); }},
        {"the shown restaurant is blown up", [] { return close_down(shown_restaurant(), true); }},
        {"all own restaurants", [] { return close_all(own()); }},
        {"all restaurants of the competitors", [] { return for_rivals(close_all); }},
        {"own warehouses", [] { return lose_warehouses(own()); }},
        {"warehouses of the competitors", [] { return for_rivals(lose_warehouses); }},
        {"own headquarters", [] { own().go_bankrupt(false); return true; }},
        {"competitors are bankrupt", [] { return for_rivals([](Company& c) { close_all(c); g().rivals()->close_down(c); return true; }); }},
        {"the shown person leaves", [] { return shown_person() && (sim::remove_person(g(), *shown_person()), true); }},
        {"the shown person is dead", [] { return shown_person() && !is_employee(*shown_person()) && (shown_person()->set_state(sim::State::Gone), g().people_left() = 1, move_figures(1), true); }},
        {"the shown person is arrested", [] { return shown_person() && (shown_person()->condition() = sim::Condition::Arrested, shown_person()->hidden() = 1, true); }},
        {"the shown person is abducted", [] { return shown_person() && (shown_person()->condition() = sim::Condition::Abducted, true); }},
        {"the shown person has another role", [] { return shown_person() && (shown_person()->role() = Role::Resident, true); }},
        {"own staff of the headquarters", [] {
            const auto all = all_of<sim::Henchman>(own().staff());
            for (sim::Henchman* const h : all) own().dismiss(h->person);
            return !all.empty();
        }},
        {"employees of the shown restaurant", [] { return shown_restaurant() && dismiss_everybody(*shown_restaurant()); }},
        {"one employee of every restaurant", [] {
            for (Company* const c : companies()) for (Restaurant* const r : all_of<Restaurant>(c->restaurants())) if (const auto shifts = all_of<sim::Shift>(r->staff()); !shifts.empty()) r->dismiss(shifts.back(), 0);
            return true;
        }},
        {"all employees", [] {
            for (Company* const c : companies()) for (Restaurant* const r : all_of<Restaurant>(c->restaurants())) dismiss_everybody(*r);
            return true;
        }},
        {"applicants", [] {
            const auto all = all_of<sim::Applicant>(town().applicants());
            for (sim::Applicant* const a : all) town().dismiss_applicant(a);
            return !all.empty();
        }},
        {"furniture", [] {
            if (!shown_restaurant()) return false;
            const auto all = all_of<sim::Furniture>(shown_restaurant()->furniture());
            for (sim::Furniture* const f : all) shown_restaurant()->remove_furniture(f);
            return !all.empty();
        }},
        {"own recipes", [] {
            const auto all = all_of<sim::Recipe>(own().recipes());
            for (sim::Recipe* const r : all) own().remove_recipe(r);
            return !all.empty();
        }},
        {"posters", [] {
            bool any = false;
            for (Company* const c : companies()) any |= take_posters_down(*c);
            return any;
        }},
        {"the contest", [] { return town().contest_hours() && (town().finish_contest(), sim::tell_window(g().main_window(), sim::kContestIsOver), true); }},
        {"letters", [] { return g().messages().all().count && (g().messages().clear(), true); }},
        {"a competitor builds at the shown place", [] { return build_there(g().shown_building().get()); }},
        {"everything", [] {
            for (Company* const c : companies()) {
                close_all(*c);
                lose_warehouses(*c);
                c->go_bankrupt(false);
                for (sim::Recipe* const r : all_of<sim::Recipe>(c->recipes())) c->remove_recipe(r);
            }
            return true;
        }},
    };
    return all;
}

// ---- what happens then --------------------------------------------------------------------------------------------------------------------------
// What an element of this kind tells its window: see notify() in src/sim/gui_*.cpp.
bool can_send(gui::Kind kind, gui::Note note) {
    using gui::Kind;
    switch (note) {
    case gui::Note::Hover:
    case gui::Note::HoverLeave: return true;
    case gui::Note::Button:
    case gui::Note::RightButtonDown:
    case gui::Note::RightButtonUp: return kind == Kind::Button || kind == Kind::TextButton;
    case gui::Note::Edit:
    case gui::Note::EditCancel: return kind == Kind::Input;
    case gui::Note::Slider:
    case gui::Note::SliderChanged:
    case gui::Note::SliderStart: return kind == Kind::Slider;
    case gui::Note::Static: return kind == Kind::Text || kind == Kind::Picture;
    case gui::Note::StaticRightClick:
    case gui::Note::AnimationStopped: return kind == Kind::Picture;
    default: return kind == Kind::Canvas && note >= gui::Note::Graphic && note <= gui::Note::GraphicRightRelease;
    }
}
void add_notes(std::vector<Step>& steps, gui::Window* w) {
    static auto* const place = static_cast<int32_t*>(sim::host().allocate(sizeof(gui::Mouse)));   // of the mouse, as some notes tell it
    std::fill_n(place, sizeof(gui::Mouse) / sizeof(int32_t), 10);
    for (WindowNote n : every_event(*w)) {
        if (gui::Element* const e = n.id == gui::Window::kNoElement ? nullptr : w->find(n.id)) {
            const bool has_number = e->kind == gui::Kind::Slider || n.note == gui::Note::Button;
            if (!can_send(e->kind, n.note) || (n.value && !has_number)) continue;
            if (n.note == gui::Note::Hover) n.value = e->help.value;
            else if (e->kind == gui::Kind::Input) n.value = w->tell(n.id, e->kind, gui::Message::GetText);
            else if (e->kind == gui::Kind::Canvas) n.value = guest::to_guest(place);
        }
        steps.push_back({Step::Note, w->number, n});
    }
}
void add_common(std::vector<Step>& steps) {
    for (const Step::Kind k : {Step::Draw, Step::Tick, Step::Wheel, Step::Move}) steps.push_back({k, 0, {}});
    for (const int32_t key : {13, 27, 32, 0x50, 0x70, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78}) steps.push_back({Step::Key, 0, {key, {}, 0}});
    steps.push_back({Step::Deliver, 0, {}});
    if (!sim::has_game()) return;
    for (const Step::Kind k : {Step::Again, Step::Draw, Step::Hour, Step::Figures, Step::Draw}) steps.push_back({k, 0, {}});
    for (int32_t view = sim::Game::CityView; view <= sim::Game::StatisticsView; ++view) steps.push_back({Step::View, 0, {view, {}, 0}});
}
std::vector<gui::Event> take_messages() {
    std::vector<gui::Event> all;
    gui::MenuSystem& m = menu();
    for (int32_t i = m.event_first; i != m.event_end; i = (i + 1) % gui::MenuSystem::kQueue) all.push_back(m.events[i]);
    m.drop_events();
    return all;
}
void give_messages(std::vector<gui::Event>& all) {
    for (const gui::Event& e : all) menu().post(e.handler, e.window, e.id, e.note, e.value);
    all.clear();
    menu().deliver();
}
void change_view_if_wanted() {
    constexpr int32_t kFailedMission = 12;                  // plays a film and waits for the user
    if (!sim::has_game() || !g().next_view() || g().next_view() == kFailedMission) return;
    sim::change_to_next_view(g());
    menu().deliver();
}
// By the user, at this moment.
bool can_be_used(gui::Window& w, const WindowNote& n) {
    if (!w.shown || (menu().modal && menu().modal.get() != &w)) return false;
    if (n.id == gui::Window::kNoElement) return true;
    const gui::Element* const e = w.find(n.id);
    return e && e->visible && !e->locked && (n.note == gui::Note::Hover || n.note == gui::Note::HoverLeave ? e->reports_hover : e->feels_mouse);
}
// Also in the main menu, where there is no game. The page is the window in front then.
gui::Window* dialog() { return sim::has_game() ? g().dialog().get() : nullptr; }
gui::Window* page() {
    if (sim::has_game()) return g().page().get();
    const std::vector<gui::Window*> all = open_windows();
    return all.empty() ? nullptr : all.back();
}
// False: the window is not there any more.
bool take_step(const Step& s, std::vector<gui::Event>& waiting) {
    constexpr uint32_t kForward = 120u << 16;
    switch (s.kind) {
    case Step::Note: {
        gui::Window* const w = menu().find(s.window);
        if (!w) return false;
        if (!can_be_used(*w, s.note)) return true;
        const bool had_dialog = dialog();
        w->notify(s.note.id, s.note.note, s.note.value);
        menu().deliver();
        if (s.note.note == gui::Note::WindowHide || s.note.note == gui::Note::Shutdown) return false;     // nobody uses it afterwards
        if (!had_dialog && dialog()) sim::close_dialog(g());    // else the next question could not open
        break;
    }
    case Step::Deliver: give_messages(waiting); break;
    case Step::Draw: menu().draw_if_changed(); return true;
    case Step::Tick: menu().tick(); break;
    case Step::Key: menu().press_key(s.note.id); break;
    case Step::Wheel: menu().turn_wheel(kForward, 300u << 16 | 700); break;
    case Step::Move: for (int32_t y = 40; y < 760; y += 60) for (int32_t x = 20; x < 1020; x += 50) menu().mouse(int32_t(gui::InputMessage::kMouseMove), x, y, 0); break;
    case Step::Hour: g().end_hour(); break;
    case Step::Figures: move_figures(10); break;
    case Step::Again: g().next_view() = g().view(); break;
    case Step::View: g().next_view() = s.note.id; break;
    }
    menu().deliver();
    change_view_if_wanted();
    return s.kind != Step::Note || menu().find(s.window);
}
// All steps, each in the first copy that comes so far. When a window closes or the copy crashes, a new copy goes on from where nothing has happened yet.
void take_all(const std::vector<Step>& steps, std::vector<gui::Event>& waiting) {
    auto* const at = static_cast<std::atomic<int>*>(mmap(nullptr, sizeof(std::atomic<int>), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0));
    const int n = int(steps.size());
    for (int first = 0; first < n;) {
        *at = first;
        const int end = in_copy([&] {
            for (int i = first; i < n; ++i) {
                *at = i;
                alarm(kPatience);
                g_passes = 0;
                g_now.crash.step = steps[size_t(i)];
                g_now.crash.is_first = i == first;
                if (take_step(steps[size_t(i)], waiting)) continue;
                give_messages(waiting);
                menu().draw_if_changed();
                _exit(kWindowClosed);
            }
        });
        if (!end) break;
        const int now = *at;
        first = end == kCrashed && now != first ? now : now + 1;    // a crash after other steps: once more, alone
    }
    g_results->steps += n;
    munmap(at, sizeof *at);
}

// Clicks that come too late are dropped: sim::is_too_late(). Without that some of them crash. The others have to make no difference: when all
// messages about the loss have arrived, everything must be as if the page had taken the click.
constexpr const char* kStateNames[] = {"view", "next view", "page", "subject", "restaurant", "building", "person", "furniture", "dialog", "windows", "money", "changes", "recipe"};
using State = std::array<uint32_t, std::size(kStateNames)>;
State state_now() {
    uint32_t windows = 0, changes = 0;
    for (const gui::Window* const w : open_windows()) if (w->shown) windows = windows * 31 + w->handler;
    for (Company* const c : companies()) for (Restaurant* const r : all_of<Restaurant>(c->restaurants())) changes = changes * 31 + uint32_t(r->pending_change()) + uint32_t(r->staff().count);
    return {uint32_t(g().view()), uint32_t(g().next_view()), uint32_t(g().page_number(g().view())), uint32_t(g().subject()), g().shown_restaurant().value, g().shown_building().value, g().shown_person().value,
            g().shown_furniture().value, dialog() ? dialog()->handler : 0, windows, uint32_t(int64_t(own().money())), changes, g().shown_recipe().value};
}
void compare_late_clicks(const std::vector<Step>& steps, std::vector<gui::Event>& waiting) {
    struct Ends { State states[2]; };
    auto* const ends = static_cast<Ends*>(mmap(nullptr, sizeof(Ends), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0));
    for (const Step& s : steps) {
        gui::Window* const w = s.kind == Step::Note ? menu().find(s.window) : nullptr;
        if (!w || !can_be_used(*w, s.note)) continue;
        const auto functions = port::window_functions();
        const auto f = std::ranges::find(functions, w->handler, &port::WindowFunction::handler);
        if (f == functions.end() || !sim::is_too_late(f->window, s.note.id, s.note.note)) continue;
        constexpr int32_t kSellOven = 1426;
        if (f->window == Window::SelectedOven && s.note.id == kSellOven) continue;     // is sold although it was deleted, for whatever stands in that memory
        ++g_results->late;
        int results[2];
        for (const int is_dropped : {0, 1}) results[is_dropped] = in_copy([&] {
            g_now.is_expected = true;
            if (!is_dropped) guest::call(w->handler, {guest::to_guest(w), uint32_t(s.note.id), uint32_t(s.note.note), s.note.value});
            std::vector<gui::Event> all = waiting, own_ones = take_messages();
            all.insert(all.end(), own_ones.begin(), own_ones.end());
            give_messages(all);
            change_view_if_wanted();
            ends->states[is_dropped] = state_now();
        });
        if (results[0]) ++g_results->late_crashes;
        else if (ends->states[0] == ends->states[1]) ++g_results->late_equal;
        else if (const int at = g_results->crashes.fetch_add(1); ++g_results->late_different, at < Results::kRoom) {
            Crash& c = g_results->list[at] = g_now.crash;
            c.step = s;
            c.signal = 0;
            c.is_first = 1;
            for (size_t i = 0; i < std::size(kStateNames); ++i) if (ends->states[0][i] != ends->states[1][i]) c.address |= uintptr_t(1) << i;
        }
    }
    munmap(ends, sizeof *ends);
}

void lose_and_try(const Case& c, bool only_answers, const std::vector<int32_t>& windows) {
    g_now.crash.at = c;
    g_now.crash.step = {Step::View, -1, {}};                // the loss itself
    fill_what_is_freed();
    if (!losses()[size_t(c.gone)].happen()) return;
    ++g_results->cases;
    std::vector<gui::Event> waiting;
    if (c.after_messages) {
        menu().deliver();
        change_view_if_wanted();
    } else waiting = take_messages();
    std::vector<Step> steps;
    if (dialog()) add_notes(steps, dialog());
    if (!only_answers) for (const int32_t number : windows) if (gui::Window* const w = menu().find(number); w && w != dialog()) add_notes(steps, w);
    if (c.after_messages && !only_answers && page() && std::ranges::find(windows, page()->number) == windows.end()) add_notes(steps, page());
    if (!c.after_messages && sim::has_game()) compare_late_clicks(steps, waiting);
    add_common(steps);
    take_all(steps, waiting);
}
void try_way(int32_t number, const Way& way, bool with_losses) {
    g_now.crash.at = {number, 0, 0, 0};
    g_now.crash.step = {Step::View, -2, {}};                // the way itself
    std::vector<int32_t> before;
    for (const gui::Window* const w : open_windows()) before.push_back(w->number);
    way.open();
    menu().deliver();
    std::vector<int32_t> windows;
    for (gui::Window* const w : open_windows()) {
        if (std::ranges::find(before, w->number) != before.end()) continue;
        const auto functions = port::window_functions();
        const auto f = std::ranges::find(functions, w->handler, &port::WindowFunction::handler);
        if (f == functions.end()) continue;
        ++g_results->opened[size_t(f->window)];
        if (way.with_frame || w == page() || w == dialog()) windows.push_back(w->number);
    }
    ++g_results->windows;
    if (!with_losses) return;
    std::vector<int32_t> buttons{0};                        // 0: nothing was pressed
    gui::Window* const upper = dialog() ? dialog() : page();
    if (upper && std::getenv("PC2_GONE_ALL")) for (int32_t i = 0; i < upper->count; ++i)
        if (const gui::Element& e = *upper->in_order[i].element; (e.kind == gui::Kind::Button || e.kind == gui::Kind::TextButton) && can_be_used(*upper, {e.id, gui::Note::Button, 1})) buttons.push_back(e.id);
    for (const int32_t button : buttons) in_copy([&] {
        g_now.crash.at.press = button;
        if (button) {
            const int32_t page = upper->number;
            const bool had_dialog = dialog();
            upper->notify(button, gui::Note::Button, 1);
            menu().deliver();
            change_view_if_wanted();
            if (!had_dialog && !dialog() && !menu().find(page)) return; // another window, which has a way of its own
        }
        const bool only_answers = button && dialog();
        for (int32_t gone = 0; gone < int32_t(losses().size()); ++gone) for (const int32_t after : {0, 1}) {
            alarm(0);
            if (sim::has_game() || !gone) in_copy([&] { alarm(0); lose_and_try({number, button, gone, after}, only_answers, windows); });
        }
    });
}

// ---- the report -----------------------------------------------------------------------------------------------------------------------------------
std::map<void*, std::vector<std::string>> places_of(const std::set<void*>& addresses) {     // functions and lines, the innermost first
    std::map<void*, std::vector<std::string>> all;
    Dl_info self{};
    dladdr(reinterpret_cast<void*>(&places_of), &self);
    std::string command = std::format("addr2line -a -f -C -i -e {}", self.dli_fname[0] == '/' ? self.dli_fname : fs::read_symlink("/proc/self/exe").string());
    std::vector<void*> asked;
    const auto run = [&] {
        FILE* const from = popen(command.c_str(), "r");
        char line[4096];
        size_t at = size_t(-1);
        std::string function;
        while (from && std::fgets(line, sizeof line, from)) {
            std::string s(line, std::strcspn(line, "\n"));
            if (s.starts_with("0x")) { ++at; function.clear(); continue; }
            if (function.empty()) { function = s.empty() ? "?" : s; continue; }
            if (const size_t source = s.find("/src/"); source != std::string::npos) all[asked[at]].push_back(s.substr(source + 5, s.find(' ', source) - source - 5));
            function.clear();
        }
        if (from) pclose(from);
        asked.clear();
    };
    const std::string beginning = command;
    for (void* const a : addresses) {
        command += std::format(" {:#x}", reinterpret_cast<uintptr_t>(a) - reinterpret_cast<uintptr_t>(self.dli_fbase) - 1);
        asked.push_back(a);
        if (asked.size() == 500) { run(); command = beginning; }
    }
    if (!asked.empty()) run();
    return all;
}
std::string text_of(const Step& s) {
    constexpr const char* kNames[] = {"note", "messages arrive", "draw", "timer", "key", "wheel", "mouse moves", "an hour passes", "figures move", "opens again", "view"};
    if (s.window == -1) return "the loss";
    if (s.window == -2) return "opening";
    if (s.kind == Step::Note) return std::format("note {} of {} with {}", int32_t(s.note.note), s.note.id, s.note.value);
    return s.kind == Step::Key || s.kind == Step::View ? std::format("{} {}", kNames[s.kind], s.note.id) : kNames[s.kind];
}

class PagesOfTheGone : public WithoutProgram, public testing::WithParamInterface<int> {
protected:
    static constexpr int kAll = -1;
    std::vector<Way> all;
    // Finds the ways on the thread of the windows, and tries those of this part in copies. Without losses it only opens them.
    void try_all(const std::function<std::vector<Way>()>& find_ways, int part, bool with_losses) {
        void* const shared = mmap(nullptr, sizeof(Results), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
        ASSERT_NE(shared, MAP_FAILED);
        g_results = static_cast<Results*>(shared);
        MainThread::install();
        pid_t judge = 0;
        const auto begin_judge = [&] {
            all = find_ways();
            judge = fork();
            if (judge) return;
            prctl(PR_SET_PDEATHSIG, SIGKILL);
            MainThread::begin_copy();
            MainThread::each_pass = answer_like_a_user;
            setpgid(0, 0);                                  // so that all copies can be ended together
            watch_faults();
            const char* const only = std::getenv("PC2_GONE_ONLY");
            for (int32_t i = 0; i < int32_t(all.size()); ++i) if (only ? all[size_t(i)].name.find(only) != std::string::npos : part == kAll || i % kShards == part) {
                const auto begin = clock::now();
                const int cases = g_results->cases, steps = g_results->steps, crashes = g_results->crashes;
                in_copy([&] { alarm(0); try_way(i, all[size_t(i)], with_losses); });
                if (std::getenv("PC2_GONE_LIST")) std::fprintf(stderr, "%-50s %6.1f s, %4d cases, %8d steps, %6d crashes\n", all[size_t(i)].name.c_str(), std::chrono::duration<double>(clock::now() - begin).count(), g_results->cases - cases, g_results->steps - steps, g_results->crashes - crashes);
            }
            _exit(0);
        };
        while (!judge) MainThread::run([&] {
            if (!sim::has_game()) return begin_judge();
            const NoStep now(std::try_to_lock);
            if (!now.holds) return;
            const sim::Locked timers(g().timers().lock);    // no copy has the thread that could leave it
            g().windows_act() = 0;                          // this thread's own; the copies begin outside of it
            begin_judge();
        });
        int status = 0;
        const char* const seconds = std::getenv("PC2_GONE_SECONDS");
        if (!Game::wait([&] { return waitpid(judge, &status, WNOHANG) == judge; }, (seconds ? std::atoi(seconds) : 1000) * 1000)) {
            kill(-judge, SIGKILL);
            waitpid(judge, &status, 0);
        }
        EXPECT_TRUE(WIFEXITED(status) && WEXITSTATUS(status) == 0) << "the copies did not come to the end";
        report(part);
    }
    void report(int part) {
        const Results& r = *g_results;
        const int crashes = std::min(r.crashes.load(), Results::kRoom);
        std::set<void*> addresses;
        for (int i = 0; i < crashes; ++i) addresses.insert(r.list[i].stack, r.list[i].stack + r.list[i].frames);
        const auto places = places_of(addresses);
        struct Class { int count = 0, alone = 0; std::set<int32_t> ways; const Crash* example = nullptr; };
        std::map<std::string, Class> classes;
        const char* const list = std::getenv("PC2_GONE_LIST");
        std::ofstream file(list ? std::format("{}.{}", list, part) : "/dev/null");
        const auto describe = [&](const Crash& c) {
            return std::format("{} | pressed {} | {} | {} | {}", all[size_t(c.at.way)].name, c.at.press, losses()[size_t(c.at.gone)].name, c.at.after_messages ? "after its messages" : "at once", text_of(c.step));
        };
        for (int i = 0; i < crashes; ++i) {
            const Crash& c = r.list[i];
            Dl_info known;                                      // our own tables are somewhere else in every run
            std::string changes;
            for (size_t k = 0; k < std::size(kStateNames); ++k) if (!c.signal && c.address >> k & 1) changes += std::string(" ") + kStateNames[k];
            std::string where = !c.signal ? "a dropped click would have changed" + changes : c.signal == SIGALRM ? "does not end:" : c.signal == SIGABRT ? "ends itself:" : dladdr(reinterpret_cast<void*>(c.address), &known) ? "outside of a table:" : std::format("address {:#x}:", c.address);
            for (int k = 0, shown = 0; k < c.frames && shown < 4; ++k) if (const auto it = places.find(c.stack[k]); it != places.end())
                for (const std::string& p : it->second) if (p.starts_with("sim/") && shown < 4) { where += " " + p.substr(4); ++shown; }
            file << where << " | " << describe(c) << (c.is_first ? "" : " (after others)") << "\n";
            Class& k = classes[where];
            ++k.count;
            k.alone += c.is_first;
            k.ways.insert(c.at.way);
            if (!k.example || (!k.example->is_first && c.is_first)) k.example = &c;
        }
        int opened = 0;
        for (const auto& n : r.opened) opened += n != 0;
        std::cout << std::format("{} clicks came too late: {} crash without the check, {} make no difference, {} do\n", r.late.load(), r.late_crashes.load(), r.late_equal.load(), r.late_different.load());
        std::cout << std::format("{} ways to open windows, {} cases, {} steps, {} kinds of windows; {} crashes at {} places, {} copies did not end\n", r.windows.load(), r.cases.load(), r.steps.load(), opened, r.crashes.load(), classes.size(), r.unfinished.load());
        for (const auto& [where, k] : classes) ADD_FAILURE() << std::format("{} times ({} alone, {} ways): {}\n  {}", k.count, k.alone, k.ways.size(), where, describe(*k.example));
    }
    void load_day() {
        const char* const saves = std::getenv("PC2_SAVE_DIR");
        if (!saves) GTEST_SKIP() << "PC2_SAVE_DIR is not set";
        ASSERT_NO_FATAL_FAILURE(load(fs::path(saves) / "day-one-noon.piz"));
    }
};
class WindowsOfTheMenu : public PagesOfTheGone {
protected:
    bool enter() override { return game->to_menu(); }
};
class WindowsOfAGame : public PagesOfTheGone {};
std::vector<Way> ways_of_a_game() {
    build_world();
    std::vector<Way> all = ways();
    for (Way& w : ways_after_a_game()) all.push_back(std::move(w));
    return all;
}
} // namespace

TEST_P(PagesOfTheGone, DoNotCrash) {
    load_day();
    if (IsSkipped() || HasFatalFailure()) return;
    try_all(ways_of_a_game, GetParam(), true);
}
INSTANTIATE_TEST_SUITE_P(Part, PagesOfTheGone, testing::Range(0, kShards));
TEST_F(WindowsOfTheMenu, DoNotCrash) { try_all(ways_of_the_menu, kAll, true); }

// So that nobody forgets a new one here.
TEST_F(WindowsOfAGame, AreAllOpened) {
    constexpr Window kElsewhere[] = {Window::StartScreen, Window::CharacterSelection, Window::FreeGame, Window::MissionGoals, Window::StartLoadGame, Window::StartOptions,    // in the main menu
                                     Window::PleaseWait, Window::PleaseWaitWithProgress, Window::MissionFailed};   // they close by themselves, or play a film
    load_day();
    if (IsSkipped() || HasFatalFailure()) return;
    try_all(ways_of_a_game, kAll, false);
    for (const port::WindowFunction& f : port::window_functions()) {
        const bool is_elsewhere = std::ranges::find(kElsewhere, f.window) != std::end(kElsewhere);
        EXPECT_TRUE(is_elsewhere || g_results->opened[size_t(f.window)]) << "nobody opens window " << int(f.window);
    }
}

// ---- questions: "yes" is for what was asked about, whatever has moved into its place meanwhile -----------------------------------------------------
namespace {
struct Question { std::string name; std::function<bool()> is_right; };
void press(int32_t button) {
    page()->notify(button, gui::Note::Button, 1);
    menu().deliver();
}
bool say_yes() {
    constexpr int32_t kYes = 1073;
    if (!dialog()) return false;
    dialog()->notify(kYes, gui::Note::Button, 1);
    menu().deliver();
    change_view_if_wanted();
    return true;
}
void open_restaurant(Company& c, int32_t page_number) {
    g().shown_restaurant() = c.restaurants().at<Restaurant>(0);
    g().page_number(sim::Game::RestaurantView) = page_number;
    change_view(sim::Game::RestaurantView);
}
std::vector<const sim::Employee*> staff_of(Restaurant& r) {
    std::vector<const sim::Employee*> all;
    for (sim::Shift* const s : all_of<sim::Shift>(r.staff())) all.push_back(s->employee.get());
    return all;
}
void lose_employee(Restaurant& r, const sim::Employee* e) {
    for (sim::Shift* const s : all_of<sim::Shift>(r.staff())) if (s->employee.get() == e) return r.dismiss(s, 0);
}
enum class Lost { Nobody, HimHimself, SomebodyBefore };
// Presses a button about the last employee, loses somebody, and says yes. Returns whether exactly the right ones have left.
bool dismiss_on_page(const std::function<void()>& open, int32_t& line, Lost lost) {
    constexpr int32_t kDismiss = 1151;
    Restaurant& r = *own().restaurants().at<Restaurant>(0);
    open();
    std::vector<const sim::Employee*> expected = staff_of(r);
    if (expected.size() < 3) return false;
    line = int32_t(expected.size()) - 1;
    if (lost == Lost::HimHimself) line = 0;                 // another one moves up
    const sim::Employee* const meant = expected[size_t(line)];
    press(kDismiss);
    const sim::Employee* const gone = lost == Lost::HimHimself ? meant : lost == Lost::SomebodyBefore ? expected[0] : nullptr;
    if (gone) lose_employee(r, gone);
    menu().deliver();
    if (!say_yes()) return false;
    std::erase(expected, meant);
    std::erase(expected, gone);
    return staff_of(r) == expected;
}
bool bribe(Lost lost) {
    constexpr int32_t kSpoilSkill = 1293;
    Restaurant& r = *rivals()[0]->restaurants().at<Restaurant>(0);
    for (Company* const c : companies()) c->protects()[rivals()[0]->number()] = 0;    // who pays for protection cannot be attacked
    open_restaurant(*rivals()[0], 2);
    const std::vector<const sim::Employee*> all = staff_of(r);
    if (all.size() < 3) return false;
    int32_t& line = sim::object_windows().staff_position;
    line = lost == Lost::HimHimself ? 0 : int32_t(all.size()) - 1;
    auto* const meant = const_cast<sim::Employee*>(all[size_t(line)]);
    press(kSpoilSkill);
    if (lost != Lost::Nobody) lose_employee(r, all[0]);
    menu().deliver();
    const double money = own().money();
    if (!say_yes()) return false;
    const bool has_paid = own().money() < money;
    return lost == Lost::HimHimself ? !has_paid : has_paid && !meant->is_stable();
}
int32_t closing_restaurants() {
    int32_t n = 0;
    for (Restaurant* const r : all_of<Restaurant>(own().restaurants())) n += r->pending_change() != Restaurant::NoChange;
    return n;
}
bool close_restaurant(int32_t button, bool is_lost, const std::function<void()>& open) {
    open();
    press(button);
    const double money = own().money();
    if (is_lost) close_down(own().restaurants().at<Restaurant>(0));
    const double after_loss = own().money();
    if (!say_yes()) return false;
    return is_lost ? closing_restaurants() == 0 && own().money() == after_loss : closing_restaurants() == 1 && money <= own().money();
}
bool build(bool is_lost) {
    constexpr int32_t kWarehouse = 8041;                    // the second kind
    Building* const plot = town().random_building(BuildingType::Residence, nullptr, false);
    open_town_page_about(3, plot);
    page()->notify(kWarehouse, gui::Note::Hover);
    press(kWarehouse);
    if (is_lost && !build_there(plot)) return false;
    const int32_t owner = plot->company();
    const double money = own().money();
    if (!say_yes()) return false;
    return is_lost ? plot->company() == owner && own().money() == money : plot->company() == own().number() && own().money() < money;
}
} // namespace

TEST_F(WindowsOfAGame, AnswersAreForWhatWasMeant) {
    load_day();
    if (IsSkipped() || HasFatalFailure()) return;
    constexpr int32_t kGiveUp = 1103, kSellAll = 1470;
    const auto staff_page = [] { open_restaurant(own(), 2); };
    const auto statistics = [] {
        g().shown_restaurant() = own().restaurants().at<Restaurant>(0);
        g().page_number(sim::Game::StatisticsView) = 2;
        change_view(sim::Game::StatisticsView);
    };
    const auto furniture = [] {
        open_restaurant(own(), 3);
        const auto pieces = all_of<sim::Furniture>(own().restaurants().at<Restaurant>(0)->furniture());
        const auto chair = std::ranges::find(pieces, uint8_t(sim::FurnitureKind::Chair), &sim::Furniture::kind);
        sim::show_subject(g(), nullptr, nullptr, *chair, true);
        menu().deliver();
    };
    std::vector<Question> all;
    for (const auto& [lost, how] : {std::pair{Lost::Nobody, "nobody is lost"}, {Lost::HimHimself, "he is gone"}, {Lost::SomebodyBefore, "somebody before him is gone"}}) {
        all.push_back({std::format("dismiss, {}", how), [=] { return dismiss_on_page(staff_page, sim::branch_views().staff.marked, lost); }});
        all.push_back({std::format("dismiss in the statistics, {}", how), [=] { return dismiss_on_page(statistics, sim::town_view_state().staff.employee, lost); }});
        all.push_back({std::format("bribe, {}", how), [=] { return bribe(lost); }});
    }
    for (const bool is_lost : {false, true}) {
        const char* const how = is_lost ? "it is gone" : "it is there";
        all.push_back({std::format("give up, {}", how), [=] { return close_restaurant(kGiveUp, is_lost, [] { open_restaurant(own(), 1); }); }});
        all.push_back({std::format("sell all furniture, {}", how), [=] { return close_restaurant(kSellAll, is_lost, furniture); }});
        all.push_back({std::format("build, {}", is_lost ? "a competitor was faster" : "it is free"), [=] { return build(is_lost); }});
    }
    std::vector<int> ends(all.size(), -1);
    MainThread::install();
    for (bool is_done = false; !is_done;) MainThread::run([&] {
        const NoStep now(std::try_to_lock);
        if (!now.holds) return;
        const sim::Locked timers(g().timers().lock);
        g().windows_act() = 0;
        build_world();
        g_results = static_cast<Results*>(mmap(nullptr, sizeof(Results), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0));
        constexpr int kWrong = 1;
        for (size_t i = 0; i < all.size(); ++i) ends[i] = in_copy([&] {
            MainThread::begin_copy();
            watch_faults();
            if (!all[i].is_right()) _exit(kWrong);
        });
        is_done = true;
    });
    for (size_t i = 0; i < all.size(); ++i) EXPECT_EQ(ends[i], 0) << all[i].name;
}

int main(int argc, char** argv) {
    testing::InitGoogleTest(&argc, argv);
    const int result = RUN_ALL_TESTS();
    std::fflush(nullptr);
    _exit(result);                                          // threads of the game are still running
}
