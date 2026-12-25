// The pages about competitors and about what the user clicks: people, buildings, furniture.
#include "views.h"
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/furniture.h"
#include "sim/map.h"
#include "sim/object_windows.h"
#include "sim/player.h"
#include "sim/restaurant.h"
#include "sim/warehouse.h"
#include "sim/window_events.h"

namespace pc2::live {
using sim::Window;
using sim::Role;
using guest::addr;
using guest::to_guest;

class ObjectViews : public ViewCompare {
protected:
    // What decides about crimes. Combined, so that every price and every refusal comes up.
    enum State : uint32_t { Rich = 1, Rewards = 2, HalfPrice = 4, Punishments = 8, Criminals = 16, Protected = 32, Headquarters = 64 };
    static constexpr uint32_t kCrimeStates[] = {0, Rich, Rich | Criminals, Rich | Criminals | Protected, Rich | Criminals | Headquarters, Criminals | Headquarters, Rich | Criminals | Headquarters | Rewards,
                                                Rich | Criminals | Headquarters | HalfPrice, Rich | Criminals | Headquarters | Punishments, Rich | Criminals | Headquarters | HalfPrice | Punishments,
                                                Rich | Headquarters, Rich | Headquarters | Rewards, Rich | Headquarters | Punishments};

    static sim::Game& g() { return sim::game(); }
    static sim::Company& own() { return *g().company(g().own_company()); }
    static sim::Company* rival(int nth = 0) {
        for (int32_t i = 0; i < sim::kCompanies; ++i) if (sim::Company* const c = g().company_or_none(i); c && c->number() != own().number() && !nth--) return c;
        return nullptr;
    }
    static void set_state(uint32_t s) {
        const int32_t me = g().own_player_company();
        own().money() = s & Rich ? 5'000'000.0 : 120.0;
        auto* const missions = guest::ptr<int32_t>(to_guest(g().player(0)->missions().get()));
        int32_t *const rewards = missions + 0x88 / 4, *const punishments = missions + 0x16c / 4;
        for (int i = 1; i < 57; ++i) {
            rewards[i] = s & Rewards && i != 4 && i != 5 ? (i == 48 ? 0 : 2) : 0;
            punishments[i] = s & Punishments ? 2 : 0;
        }
        if (s & HalfPrice) rewards[4] = rewards[5] = 3;
        for (int32_t c = 0; c < sim::kCompanies; ++c) if (sim::Company* const other = g().company_or_none(c)) {
            other->protects()[me] = 0;
            own().protects()[c] = c != me && s & Protected ? 1 : 0;
        }
        if (s & Headquarters) {
            sim::City& city = g().played_city();
            if (!own().headquarters()) for (int32_t i = 0; i < city.buildings().count; ++i) if (auto* const b = city.buildings().at<sim::Building>(i); b->type() == sim::BuildingType::Office) own().headquarters() = b;
            city.headquarters_level()[own().number()] = 6;
            city.police_stations() = 2;
        }
        if (s & Criminals) for (const Role role : {Role::Gangster, Role::Thug, Role::Courier, Role::Guard}) for (int i = 0; i < 6; ++i)
            if (auto* const p = guest::ptr<sim::Person>(method(0x483c90, uint32_t(role), 1))) guest::thiscall(0x4e2080, to_guest(&own()), {uint32_t(p->id()), uint32_t(role)});
    }

    // How often the lock of the heap was taken: native code makes no texts of its own there.
    static void same(const std::string& what, const std::function<void()>& script, CompareOptions o = {}) {
        o.ignore.push_back({0x585798, 8});
        ViewCompare::same(what, script, o);
    }

    // Opens a window as the page of the view and fills it.
    static void open_page(Window kind, addr fill, std::initializer_list<uint32_t> more = {}) {
        if (g().dialog()) method(0x482890);
        sim::Person* const subject = g().shown_person().get();      // the end of a page about a guest forgets him
        if (g().page()) method(0x482880);
        g().shown_person() = subject;
        const addr number = text("", 0x100);
        const addr w = guest::call(port::window_functions()[size_t(kind)].builder, {number});
        g().page() = guest::ptr<gui::Window>(w);
        std::vector<uint32_t> args{w};
        args.insert(args.end(), more);
        args.resize(4);
        guest::call(fill, {args[0], args[1], args[2], args[3]});
        call(0x523d60, {guest::ref<uint32_t>(number)});
    }
    static void record_texts(gui::Window* w) {
        if (!w) return;
        Hash h;
        for (int32_t i = 0; i < w->count; ++i) {
            gui::Element& e = *w->in_order[i].element;
            h.add(uint32_t(e.visible));
            if (e.kind == gui::Kind::Text || e.kind == gui::Kind::TextButton) {
                const uint32_t s = guest::thiscall(0x52fdd0, to_guest(w), {uint32_t(e.id), uint32_t(e.kind), uint32_t(gui::Message::GetText), 0, 0});
                if (s) for (const char* c = guest::ptr<char>(s); *c; ++c) h.add(uint32_t(uint8_t(*c)));
            } else if (e.kind == gui::Kind::Slider) h.add(guest::thiscall(0x52fdd0, to_guest(w), {uint32_t(e.id), uint32_t(e.kind), uint32_t(gui::Message::GetValue), 0, 0}));
        }
        record(h.value());
    }
    static void send(Window kind, const std::function<void()>& open, const Event& e) {
        gui::Window* w = find(kind);
        if (!w) {
            open();
            w = find(kind);
            if (!w) return;
        }
        record(uint32_t(e.id));
        guest::call(w->handler, {to_guest(w), uint32_t(e.id), uint32_t(e.note), e.value});
        w = find(kind);
        record_state(w);
        record_texts(w);
        if (g().dialog()) {
            record_texts(g().dialog().get());
            method(0x482890);
        }
    }
    // Clicks everything, then the answers. After every one the dialog is closed, as otherwise the next one could not open.
    static void click_all(Window kind, const std::function<void()>& open, const std::vector<Event>& answers = {}) {
        open();
        gui::Window* const w = find(kind);
        record(w != nullptr);
        if (!w) return;
        record_texts(w);
        std::vector<Event> events;
        for (int32_t i = 0; i < w->count; ++i) {
            const gui::Element& e = *w->in_order[i].element;
            if (e.kind == gui::Kind::Button || e.kind == gui::Kind::TextButton) for (const uint32_t v : {1u, 0u}) events.push_back({e.id, gui::Note::Button, v});
        }
        for (const Event& e : events) send(kind, open, e);
        for (const Event& e : answers) send(kind, open, e);
    }
    static std::vector<Event> answers(std::initializer_list<int32_t> ids) {
        std::vector<Event> all;
        for (const int32_t id : ids) all.push_back({id, gui::Note::Answer, 1});
        return all;
    }
    static sim::Restaurant* restaurant(sim::Company* c, int32_t at = 0) { return c && c->restaurants().count > at ? c->restaurants().at<sim::Restaurant>(at) : nullptr; }
    static sim::Restaurant* staffed_rival() {
        for (int n = 0; sim::Company* const c = rival(n); ++n) for (int32_t i = 0; i < c->restaurants().count; ++i) if (auto* const r = restaurant(c, i); r->staff().count > 2) return r;
        return restaurant(rival());
    }
    static sim::Person* person(const std::function<bool(sim::Person&)>& wanted, int nth = 0) {
        for (int32_t i = 0; i < g().people().count; ++i) if (wanted(*g().person(i)) && !nth--) return g().person(i);
        return nullptr;
    }
    static sim::Building* building(sim::BuildingType t) {
        const sim::List& all = g().played_city().buildings();
        for (int32_t i = 0; i < all.count; ++i) if (all.at<sim::Building>(i)->type() == t) return all.at<sim::Building>(i);
        return nullptr;
    }
    static void show(sim::Person* p) { g().shown_person() = p; g().shown_building() = nullptr; }

    // One comparison for every state of crime.
    void crimes(Window kind, addr fill, std::initializer_list<uint32_t> more, const std::function<bool()>& subject, const std::vector<Event>& events) {
        for (const uint32_t s : kCrimeStates) same(std::format("window {}, state {}", int(kind), s), [&, s] {
            set_state(s);
            record(1);
            if (!subject()) return;
            click_all(kind, [&] { subject(); open_page(kind, fill, more); }, events);
        });
    }
    void rival_page(Window kind, addr fill, std::initializer_list<uint32_t> more, const std::vector<Event>& events) {
        crimes(kind, fill, more, [] { g().view() = 4; g().shown_restaurant() = staffed_rival(); return bool(g().shown_restaurant()); }, events);
    }
    static void same_events(Window kind, const std::function<void()>& open, const std::vector<Event>& more = {}) { ViewCompare::same_events(kind, open, more, {.ignore = {{0x585798, 8}}}); }
    void every_note(Window kind, addr fill, std::initializer_list<uint32_t> more, const std::function<void()>& subject, const std::vector<Event>& events = {}) {
        same_events(kind, [&] { subject(); open_page(kind, fill, more); }, events);
    }
    static void show_rival_restaurant() { g().view() = 4; g().shown_restaurant() = staffed_rival(); }
    static void show_own_restaurant() { g().view() = 4; g().shown_restaurant() = restaurant(&own()); g().shown_building() = g().shown_restaurant()->building(); }
};
constexpr const char* kMain = "third-quarter.piz";

// ---- competitors ----------------------------------------------------------------------------------------------------------------------------------
TEST_F(ObjectViews, RivalAnnoyances) { start(kMain); rival_page(Window::RivalAnnoyances, 0x4b63f0, {}, answers({sim::kOtherRestaurant, sim::kHourHasPassed, sim::kPeopleHaveMoved})); }
TEST_F(ObjectViews, RivalAttacks) {
    start(kMain);
    auto more = answers({sim::kOtherRestaurant, sim::kPeopleHaveMoved});
    more.push_back({8110, gui::Note::Slider, 3000});
    more.push_back({8139, gui::Note::Button, 1});
    more.push_back({sim::kPeopleHaveMoved, gui::Note::Answer, 1});
    more.push_back({8139, gui::Note::Button, 1});
    rival_page(Window::RivalAttacks, 0x4b7a00, {}, more);
}
TEST_F(ObjectViews, RivalStaff) {
    start(kMain);
    rival_page(Window::RivalStaff, 0x4b8da0, {}, answers({sim::kStaffHasChanged, sim::kBribeSkill, sim::kBribeSpeed, sim::kBribeMotivation, sim::kEntice, sim::kBribeSkill, sim::kHourHasPassed, sim::kPeopleHaveMoved, sim::kOtherRestaurant}));
    same("beating, and nobody at work", [] {
        set_state(Rich | Criminals);
        show_rival_restaurant();
        const auto open = [] { open_page(Window::RivalStaff, 0x4b8da0); };
        open();
        for (int i = 0; i < 9; ++i) send(Window::RivalStaff, open, {sim::kBeatUp, gui::Note::Answer, 1});
        for (int i = 0; i < 4; ++i) send(Window::RivalStaff, open, {1290, gui::Note::Button, 1});
        g().view() = 1;
        send(Window::RivalStaff, open, {9011, gui::Note::Static, 1});
        g().shown_restaurant()->staff().count = 0;
        click_all(Window::RivalStaff, open, answers({sim::kPeopleHaveMoved}));
    });
}
TEST_F(ObjectViews, RivalPages) {
    start(kMain);
    struct { Window kind; addr fill; } constexpr kPages[] = {{Window::RivalFurnishing, 0x4b81e0}, {Window::RivalInformation, 0x4b83f0}, {Window::RivalManager, 0x4b8870}, {Window::RivalMenu, 0x4b9a40}, {Window::RivalContest, 0x4b9c90}};
    for (const auto& p : kPages) every_note(p.kind, p.fill, {}, show_rival_restaurant, answers({sim::kOtherRestaurant, sim::kPeopleHaveMoved}));
    same("all of them for every restaurant", [&] {
        for (int n = 0; sim::Company* const c = rival(n); ++n) for (int32_t i = 0; i < c->restaurants().count; ++i) {
            g().shown_restaurant() = restaurant(c, i);
            for (int32_t music = -1; music < 3; ++music) for (const auto& p : kPages) {
                g().shown_restaurant()->music() = music;
                open_page(p.kind, p.fill);
                record_texts(find(p.kind));
            }
        }
    });
    same("advertising", [] {
        show_rival_restaurant();
        sim::Restaurant& r = *g().shown_restaurant();
        const addr c = guest::call(0x54e221, {0x30});
        guest::thiscall(0x50f630, c);
        guest::thiscall(0x50fb40, c, {2});
        auto* const fields = guest::ptr<int32_t>(c);
        fields[3] = r.number();
        fields[1] = 1;
        fields[8] = 100;
        g().company_or_none(r.company())->campaigns().add(guest::ptr<void>(c));
        for (int32_t means = 0; means < 16; ++means) {
            fields[5] = means;
            fields[4] = means % 13;
            open_page(Window::RivalInformation, 0x4b83f0);
            record_texts(find(Window::RivalInformation));
        }
    });
}
TEST_F(ObjectViews, RivalContest) {
    start(kMain);
    same("contest", [] {
        show_rival_restaurant();
        own().money() = 1'000'000;
        const auto open = [] { open_page(Window::RivalContest, 0x4b9c90); };
        open();
        for (int32_t i = 0; i < 6; ++i) send(Window::RivalContest, open, {1005 + i, gui::Note::Button, 0});
        send(Window::RivalContest, open, {1017, gui::Note::Button, 1});
        for (int32_t i = 0; i < 6; ++i) if (g().company_or_none(i)) send(Window::RivalContest, open, {1005 + i, gui::Note::Button, 1});
        send(Window::RivalContest, open, {1017, gui::Note::Button, 1});
        send(Window::RivalContest, open, {sim::kStartContest, gui::Note::Answer, 1});
        open();
        record_texts(find(Window::RivalContest));
    });
}
TEST_F(ObjectViews, RivalMenu) {
    start(kMain);
    same("long and short menus", [] {
        for (int n = 0; sim::Company* const c = rival(n); ++n) if (sim::Restaurant* const r = restaurant(c)) {
            g().shown_restaurant() = r;
            for (const bool special : {false, true}) {
                if (special) r->own_pizza() = c->recipes().at<sim::Recipe>(0);
                const auto open = [] { open_page(Window::RivalMenu, 0x4b9a40); };
                open();
                record_texts(find(Window::RivalMenu));
                for (const uint32_t v : {0u, 100u, 350u}) {
                    send(Window::RivalMenu, open, {1295, gui::Note::SliderChanged, v});
                    send(Window::RivalMenu, open, {1295, gui::Note::Slider, v});
                    for (int32_t id = 1286; id < 1295; ++id) send(Window::RivalMenu, open, {id, gui::Note::Button, 1});
                }
            }
        }
    });
}
TEST_F(ObjectViews, RivalScreen) {
    start(kMain);
    const auto open = [] {
        g().view() = 4;
        g().page_number(4) = 1;
        g().shown_restaurant() = staffed_rival();
        const addr number = text("", 0x200);
        const addr w = guest::call(port::window_functions()[size_t(Window::RivalScreen)].builder, {number});
        g().main_window() = guest::ptr<gui::Window>(w);
        const addr tabs = text("", 0x300);
        g().tabs() = guest::ptr<gui::Window>(guest::call(port::window_functions()[size_t(Window::RivalTabs)].builder, {tabs}));
        g().page() = nullptr;
        g().dialog() = nullptr;
        open_page(Window::RivalInformation, 0x4b83f0);
        guest::call(0x4ba0d0, {w});
        call(0x523d60, {guest::ref<uint32_t>(number)});
    };
    same("clicks", [&] {
        click_all(Window::RivalScreen, open, answers({sim::kRestaurantWasChanged, sim::kTabsHaveChanged, sim::kStarsHaveChanged, sim::kObjectIsGone, sim::kRivalIsGone, sim::kLeaveProgram, sim::kContestBegins, sim::kSubjectIsGone}));
    });
    same("choosing", [&] {
        open();
        for (int n = 0; sim::Company* const c = rival(n); ++n) for (int32_t i = 0; i < c->restaurants().count; ++i) {
            g().dialog_value() = int32_t(to_guest(restaurant(c, i)));
            g().page_number(4) = i % 2 ? 8 : 1;
            g().shown_person() = i % 3 ? nullptr : g().person(0);
            send(Window::RivalScreen, open, {sim::kOtherRestaurant, gui::Note::Answer, 1});
            send(Window::RivalScreen, open, {sim::kStaffHasChanged, gui::Note::Answer, 1});
            for (const int32_t id : {1014, 1013, 1013}) send(Window::RivalScreen, open, {id, gui::Note::Button, 1});
        }
        send(Window::RivalScreen, open, {sim::kShowRecipe, gui::Note::Answer, to_guest(own().recipes().at<sim::Recipe>(0))});
    });
    same("arrows", [&] {
        open();
        for (const int32_t id : {1013, 1014}) for (int i = 0; i < 12; ++i) send(Window::RivalScreen, open, {id, gui::Note::Button, 1});
        for (int32_t c = 0; c < sim::kCompanies; ++c) if (c != own().number() && g().company_or_none(c) && c != g().shown_restaurant()->company()) g().company(c) = nullptr;
        for (const int32_t id : {1013, 1014}) for (int i = 0; i < 6; ++i) send(Window::RivalScreen, open, {id, gui::Note::Button, 1});
    });
    same("people in the picture", [&] {
        open();
        const addr at = guest::alloc(8);
        for (uint32_t x = 200; x < 800; x += 40) for (uint32_t y = 100; y < 560; y += 40) {
            guest::ref<uint32_t>(at) = x;
            guest::ref<uint32_t>(at + 4) = y;
            guest::call(find(Window::RivalScreen)->handler, {to_guest(find(Window::RivalScreen)), 46, uint32_t(gui::Note::GraphicLeftPress), at});
            record(to_guest(g().shown_person().get()));
        }
    });
}

// ---- people -------------------------------------------------------------------------------------------------------------------------------------------
TEST_F(ObjectViews, Official) {
    start(kMain);
    const auto official = [](int n) { return person([](sim::Person& p) { return p.role() == Role::Official; }, n); };
    every_note(Window::CivilServant, 0x4bade0, {1}, [&] { show(official(0)); }, answers({sim::kPeopleHaveMoved}));
    same("visits", [&] {
        for (int n = 0; n < 3; ++n) for (const uint32_t condition : {uint32_t(-1), 2u}) if (sim::Person* const p = official(n)) {
            p->building() = restaurant(&own())->building();
            p->job() = sim::Job(0xc);
            p->field<uint32_t>(0x108) = condition;
            for (const int32_t favour : {0, 50, 98, 100}) {
                g().played_city().official_favour()[own().number()] = favour;
                show(p);
                open_page(Window::CivilServant, 0x4bade0, {0});
                record_texts(find(Window::CivilServant));
            }
        }
    });
}
TEST_F(ObjectViews, Mayor) {
    start(kMain);
    const auto mayor = [] { return person([](sim::Person& p) { return p.role() == Role::Mayor; }); };
    every_note(Window::Mayor, 0x4bb120, {1}, [&] { show(mayor()); }, answers({sim::kPeopleHaveMoved, sim::kMayorHasChanged}));
    same("favour, donations and visits", [&] {
        sim::City& city = g().played_city();
        for (const int32_t favour : {0, 39, 60, 75, 100}) for (const uint32_t donated : {0u, 90'000u}) for (const bool visits : {false, true}) {
            city.mayor_favour()[own().number()] = favour;
            city.mayor_donations()[own().number()] = donated;
            sim::Person* const p = mayor();
            p->job() = visits ? sim::Job(0xc) : sim::Job::None;
            if (visits) p->building() = restaurant(&own())->building();
            click_all(Window::Mayor, [&] { show(p); open_page(Window::Mayor, 0x4bb120, {1}); });
        }
    });
}
TEST_F(ObjectViews, RivalEmployee) {
    start(kMain);
    crimes(Window::SelectedRivalEmployee, 0x4bc530, {1}, [] {
        const auto works_for_rival = [](sim::Person& p) {
            if (p.role() < Role::Cook || p.role() > Role::ErrandBoy) return false;
            const auto* const e = g().staff().at<sim::Employee>(p.employee());
            return e && const_cast<sim::Employee*>(e)->company() >= 0 && const_cast<sim::Employee*>(e)->company() != own().number();
        };
        show(person(works_for_rival));
        return bool(g().shown_person());
    }, answers({sim::kBribeSkill, sim::kBribeSpeed, sim::kBribeMotivation, sim::kPeopleHaveMoved, sim::kEntice}));
    same("beating and abduction", [] {
        set_state(Rich | Criminals);
        const auto cook = [](sim::Person& p) { return p.role() == Role::Cook && g().staff().at<sim::Employee>(p.employee())->company() > 0 && g().staff().at<sim::Employee>(p.employee())->company() != own().number(); };
        for (int n = 0; n < 4; ++n) if (sim::Person* const p = person(cook, n)) {
            const auto open = [&] { show(p); g().shown_restaurant() = staffed_rival(); open_page(Window::SelectedRivalEmployee, 0x4bc530, {0}); };
            open();
            for (const Event& e : {Event{sim::kBeatUp, gui::Note::Answer, 1}, Event{9008, gui::Note::Button, 1}, Event{9008, gui::Note::Button, 1}}) send(Window::SelectedRivalEmployee, open, e);
        }
    });
}
TEST_F(ObjectViews, Guests) {
    start(kMain);
    const auto guest = [](sim::Person& p) { return p.is_guest(); };
    every_note(Window::SelectedGuest, 0x4c5a60, {}, [&] { show(person(guest)); }, answers({sim::kPeopleHaveMoved}));
    same("many guests", [&] {
        const auto open = [](sim::Person* p) { show(p); open_page(Window::SelectedGuest, 0x4c5a60); record_texts(find(Window::SelectedGuest)); };
        for (int32_t i = 0; i < g().people().count; i += 11) if (g().person(i)->is_guest()) open(g().person(i));
        for (int n = 0; n < 6; ++n) if (sim::Person* const p = person([](sim::Person& p) { return p.is_guest() && p.inside(); }, n)) open(p);
        for (const Role role : {Role::Celebrity, Role::FatMan, Role::CelebrityGuest}) {
            sim::Person* const p = person(guest, 3);
            p->role() = role;
            p->opinion(1) = -40;
            p->searching() = 1;
            open(p);
            g().shown_person() = person(guest, 5);
            guest::call(find(Window::SelectedGuest)->handler, {to_guest(find(Window::SelectedGuest)), uint32_t(sim::kPeopleHaveMoved), uint32_t(gui::Note::Answer), 0});
            record_texts(find(Window::SelectedGuest));
        }
    });
}

// ---- criminals, guards, police ---------------------------------------------------------------------------------------------------------------------
TEST_F(ObjectViews, Criminals) {
    start(kMain);
    // Every role with every job at a restaurant and at a headquarters, inside and outside; as one's own and as a competitor's.
    struct { Window kind; addr fill; bool is_own; } constexpr kPages[] = {{Window::SelectedCriminal, 0x4bb760, false}, {Window::SelectedOwnCriminal, 0x4befd0, true}};
    for (const auto& page : kPages) same(std::format("jobs {}", page.is_own), [&] {
        set_state(Rich | Criminals | Headquarters);
        g().shown_restaurant() = staffed_rival();
        sim::Company& boss = page.is_own ? own() : *rival();
        for (const Role role : {Role::Punk, Role::Gangster, Role::Thug, Role::Courier}) {
            if (page.is_own && role == Role::Punk) continue;
            sim::Person* p = nullptr;
            if (role == Role::Punk) p = person([](sim::Person& p) { return p.role() == Role::Punk; });
            else if (page.is_own) {
                const addr h = guest::thiscall(0x4e1e40, to_guest(&boss), {uint32_t(role)});
                if (h) p = g().people().at<sim::Person>(guest::ref<int32_t>(h));
            } else if (auto* const free = guest::ptr<sim::Person>(method(0x483c90, uint32_t(role), 1))) {
                guest::thiscall(0x4e2080, to_guest(&boss), {uint32_t(free->id()), uint32_t(role)});
                p = free;
            }
            record(p != nullptr);
            if (!p) continue;
            for (const int32_t job : {-1, 1, 2, 3, 5, 6, 0xf, 0x10, 0x11, 0x19, 0x1c, 0x1d}) for (const int32_t inside : {0, 1}) for (sim::Building* const b : {g().shown_restaurant()->building().get(), own().headquarters().get()}) {
                p->job() = sim::Job(job);
                p->inside() = inside;
                p->building() = b;
                show(p);
                open_page(page.kind, page.fill);
                record_texts(find(page.kind));
            }
            p->inside() = 0;
        }
    });
    every_note(Window::SelectedCriminal, 0x4bb760, {}, [] { show(person([](sim::Person& p) { return p.role() == Role::Punk; })); });
    every_note(Window::AssignCriminals, 0x4c1a40, {}, show_own_restaurant);   // nothing fills it
}
TEST_F(ObjectViews, Police) {
    start(kMain);
    for (const uint32_t s : {0u, uint32_t(Rich), uint32_t(Rich | Headquarters)}) for (const int32_t donated : {0, 5'000, 100'000}) same(std::format("police, state {}, {} $", s, donated), [=] {
        set_state(s);
        g().played_city().police_donations()[own().number()] = donated;
        g().shown_restaurant() = staffed_rival();
        const auto stand = [] { show(person([](sim::Person& p) { return p.role() == Role::Punk; })); open_page(Window::SelectedCriminal, 0x4bb760); };
        for (int i = 0; i < 5; ++i) {
            g().played_city().police_attention()[own().number()] = i * 25;
            click_all(Window::SelectedCriminal, stand);
            click_all(Window::PoliceStation, [] { open_page(Window::PoliceStation, 0x4c4e30); }, answers({sim::kHourHasPassed}));
        }
        show_rival_restaurant();
        for (int i = 0; i < 6; ++i) send(Window::RivalAnnoyances, [] { show_rival_restaurant(); open_page(Window::RivalAnnoyances, 0x4b63f0); }, {8025, gui::Note::Button, 1});
    });
    every_note(Window::PoliceStation, 0x4c4e30, {}, [] {}, answers({sim::kHourHasPassed}));
}
TEST_F(ObjectViews, OwnCriminal) {
    start(kMain);
    same("orders", [] {
        set_state(Rich | Criminals | Headquarters);
        sim::Restaurant* const target = staffed_rival();
        for (const Role role : {Role::Gangster, Role::Thug, Role::Courier}) for (const int32_t inside : {0, 1}) {
            const addr h = guest::thiscall(0x4e1e40, to_guest(&own()), {uint32_t(role)});
            record(h != 0);
            if (!h) continue;
            sim::Person* const p = g().people().at<sim::Person>(guest::ref<int32_t>(h));
            guest::thiscall(0x50be60, to_guest(p), {to_guest(target), 0xf});
            p->inside() = inside;
            click_all(Window::SelectedOwnCriminal, [&] { show(p); open_page(Window::SelectedOwnCriminal, 0x4befd0); }, answers({sim::kPeopleHaveMoved}));
            p->inside() = 0;
        }
    });
}
TEST_F(ObjectViews, HireCriminals) {
    start(kMain);
    for (const uint32_t s : {0u, uint32_t(Rich | Headquarters), uint32_t(Rich | Headquarters | Rewards), uint32_t(Rich | Headquarters | Punishments), uint32_t(Headquarters), uint32_t(Rich | Headquarters | Criminals)})
        for (const int32_t level : {1, 4, 6}) same(std::format("jail, state {}, level {}", s, level), [=] {
            set_state(s | Headquarters);
            g().played_city().headquarters_level()[own().number()] = level;
            const auto open = [] { open_page(Window::HireCriminals, 0x4bf980); };
            for (int i = 0; i < 3; ++i) click_all(Window::HireCriminals, open, answers({sim::kCriminalsHaveChanged, sim::kJailHasChanged}));
        });
    every_note(Window::HireCriminals, 0x4bf980, {}, [] { set_state(Rich | Headquarters); });
}
TEST_F(ObjectViews, Guards) {
    start(kMain);
    const auto free_guard = [] { return person([](sim::Person& p) { return p.role() == Role::Guard && p.hired_by() == -1; }); };
    for (const uint32_t s : {0u, uint32_t(Rich | Headquarters)}) same(std::format("guards without work, state {}", s), [=] {
        set_state(s);
        for (int i = 0; i < 3; ++i) if (sim::Person* const p = free_guard()) click_all(Window::SelectedJobSeekingGuard, [&] { show(free_guard() ? free_guard() : p); open_page(Window::SelectedJobSeekingGuard, 0x4bd340); }, answers({sim::kGuardWasHired}));
        while (sim::Person* const p = free_guard()) {       // down to the last one
            show(p);
            open_page(Window::SelectedJobSeekingGuard, 0x4bd340);
            for (const int32_t inside : {1, 0}) {
                p->inside() = inside;
                send(Window::SelectedJobSeekingGuard, [] {}, {8013, gui::Note::Button, 1});
            }
            if (p->hired_by() == -1) break;
        }
    });
    same("guards at work", [=] {
        set_state(Rich | Criminals | Headquarters);
        for (sim::Company* const c : {&own(), rival()}) {
            const Window kind = c == &own() ? Window::SelectedOwnGuard : Window::SelectedRivalGuard;
            const addr fill = c == &own() ? 0x4c54d0 : 0x4be820;
            for (int i = 0; i < 4; ++i) {
                sim::Person* p = person([&](sim::Person& p) { return p.role() == Role::Guard && p.hired_by() == c->number(); });
                if (!p && (p = free_guard())) guest::thiscall(0x4e2080, to_guest(c), {uint32_t(p->id()), uint32_t(Role::Guard)});
                record(p != nullptr);
                if (!p) break;
                for (const int32_t job : {-1, 0x12}) {
                    p->job() = sim::Job(job);
                    p->partner() = 0;
                    const auto open = [&] { show(p); open_page(kind, fill, {1}); };
                    open();
                    record_texts(find(kind));
                    send(kind, open, {sim::kPeopleHaveMoved, gui::Note::Answer, 1});
                    send(kind, open, {8000, gui::Note::Button, 1});
                    send(kind, open, {8061, gui::Note::Button, 1});
                }
                p->job() = sim::Job::None;
                if (c == &own()) send(kind, [&] { show(p); open_page(kind, fill); }, {i % 2 ? 8012 : 8013, gui::Note::Button, 1});
            }
        }
    });
}
TEST_F(ObjectViews, RivalHeadquarters) {
    start(kMain);
    crimes(Window::SelectedRivalHeadquarters, 0x4bd750, {}, [] {
        sim::Building* b = nullptr;
        for (int n = 0; sim::Company* const c = rival(n); ++n) if (c->headquarters()) b = c->headquarters().get();
        g().shown_building() = b;
        return b != nullptr;
    }, answers({sim::kPeopleHaveMoved, sim::kObjectIsGone}));
}

// ---- buildings ----------------------------------------------------------------------------------------------------------------------------------------
TEST_F(ObjectViews, Branches) {
    start(kMain);
    every_note(Window::SelectedBranch, 0x4bbfd0, {}, show_own_restaurant, answers({sim::kPeopleHaveMoved, sim::kChooseBranch}));
    every_note(Window::SelectedRivalBranch, 0x4bb650, {}, [] { g().shown_building() = staffed_rival()->building(); }, answers({sim::kPeopleHaveMoved}));
    same("every restaurant", [] {
        for (int32_t i = 0; i < own().restaurants().count; ++i) {
            g().dialog_value() = i;
            g().shown_building() = restaurant(&own(), i)->building();
            click_all(Window::SelectedBranch, [] { open_page(Window::SelectedBranch, 0x4bbfd0); }, answers({sim::kChooseBranch}));
        }
    });
}
TEST_F(ObjectViews, PublicBuildings) {
    start(kMain);
    every_note(Window::SelectedPublicBuilding, 0x4bf4d0, {}, [] { g().shown_building() = building(sim::BuildingType::Residence); }, answers({sim::kPeopleHaveMoved}));
    same("every kind", [] {
        for (int32_t t = 0; t < 36; ++t) if (sim::Building* const b = building(sim::BuildingType(t))) {
            g().shown_building() = b;
            open_page(Window::SelectedPublicBuilding, 0x4bf4d0);
            record_texts(find(Window::SelectedPublicBuilding));
        }
    });
}
TEST_F(ObjectViews, BuildingSites) {
    start(kMain);
    const auto site = [] {
        sim::Building& b = *restaurant(&own())->building();
        g().shown_building() = &b;
        b.next_type() = sim::BuildingType::Restaurant;
        b.next_sprite() = b.sprite();
        b.hours_of_work() = 5;
    };
    every_note(Window::UnderConstruction, 0x4c03c0, {}, site, answers({sim::kHourHasPassed, sim::kPeopleHaveMoved}));
    same("everything that is built", [&] {
        site();
        sim::Building& b = *g().shown_building();
        for (const int32_t type : {0xf, 0x10, 0x11, 0x1c, 0}) for (const int32_t sprite : {0x834, 0x838, 0x83c, 0x858, 0x85c, 0x860, 0x81c}) for (const int32_t hours : {1, 30, 100}) for (const int32_t company : {own().number(), -1}) {
            if (company == -1 && (type == 0x10 || type == 0x1c)) continue;      // the original needs the owner
            b.next_type() = sim::BuildingType(type);
            b.next_sprite() = sprite;
            b.hours_of_work() = hours;
            b.company() = company;
            open_page(Window::UnderConstruction, 0x4c03c0);
            record_texts(find(Window::UnderConstruction));
        }
    });
}
TEST_F(ObjectViews, Stadium) {
    start(kMain);
    const auto stadium = [] { g().shown_building() = building(sim::BuildingType::Stadium); };
    every_note(Window::Stadium, 0x4c51b0, {}, stadium, answers({sim::kHourHasPassed}));
    same("events", [&] {
        stadium();
        for (int32_t event = 0; event < 8; ++event) for (const int32_t hours : {-2, 0, 1, 20, 40, 48}) {
            g().played_city().event() = event;
            g().played_city().hours_to_event() = hours;
            for (int32_t i = event; i < g().people().count; i += 40) if (g().person(i)->is_guest()) g().person(i)->field<int32_t>(0x108) = 10;
            open_page(Window::Stadium, 0x4c51b0);
            record_texts(find(Window::Stadium));
        }
    });
}

// ---- warehouses -----------------------------------------------------------------------------------------------------------------------------------------
TEST_F(ObjectViews, Warehouses) {
    start(kMain);
    const auto show_own = [] { g().shown_building() = own().warehouses().count ? own().warehouses().at<sim::Warehouse>(0)->building().get() : nullptr; return bool(g().shown_building()); };
    struct { Window kind; addr fill; } constexpr kPages[] = {{Window::WarehouseInformation, 0x4c0ff0}, {Window::WarehouseExpansion, 0x4c16e0}, {Window::WarehouseDeliveries, 0x4c2000}};
    for (const auto& p : kPages) {
        same(std::format("window {}", int(p.kind)), [&] {
            record(1);
            for (const bool built : {false, true}) for (int32_t supplier = -1; supplier < 5; ++supplier) for (const uint32_t s : {uint32_t(Rich), uint32_t(Rich | Rewards), uint32_t(Rich | Punishments), 0u}) {
                set_state(s);
                if (!show_own()) return;
                auto& house = *own().warehouses().at<sim::Warehouse>(0);
                house.is_built() = built;
                house.supplier() = supplier;
                house.level() = (supplier + 1) % 3;
                open_page(p.kind, p.fill);
                record_texts(find(p.kind));
            }
        });
        same(std::format("events of window {}", int(p.kind)), [&] {
            set_state(Rich);
            record(1);
            if (!show_own()) return;
            g().dialog_value() = 0;
            const auto open = [&] { if (show_own()) open_page(p.kind, p.fill); };
            click_all(p.kind, open, answers({sim::kChooseWarehouseSupplier, sim::kChooseWarehouse, sim::kChooseDeliveries, sim::kHourHasPassed, sim::kPeopleHaveMoved, sim::kWarehouseIsGone}));
            for (const uint32_t v : {0u, 100u, 200u}) for (const gui::Note n : {gui::Note::Slider, gui::Note::SliderChanged}) send(p.kind, open, {1077, n, v});
            for (int i = 0; i < 4 && own().warehouses().count; ++i) {
                own().warehouses().at<sim::Warehouse>(0)->is_built() = i % 2;
                send(p.kind, open, {sim::kGiveUpWarehouse, gui::Note::Answer, 1});
            }
        });
    }
}
TEST_F(ObjectViews, WarehouseStock) {
    start(kMain);
    auto more = answers({sim::kStockHasChanged, sim::kStockWasDelivered});
    more.push_back({8015, gui::Note::Slider, 40});
    more.push_back({8018, gui::Note::Button, 1});
    every_note(Window::WarehouseStock, 0x4c0b30, {}, show_own_restaurant, more);
    same("every restaurant", [] {
        for (int32_t i = 0; i < own().restaurants().count; ++i) for (int32_t supplier = -1; supplier < 5; ++supplier) {
            show_own_restaurant();
            g().shown_restaurant() = restaurant(&own(), i);
            if (own().warehouses().count) own().warehouses().at<sim::Warehouse>(0)->supplier() = supplier;
            open_page(Window::WarehouseStock, 0x4c0b30);
            record_texts(find(Window::WarehouseStock));
        }
    });
}
TEST_F(ObjectViews, Suppliers) {
    start(kMain);
    auto more = answers({sim::kChooseSupplier, sim::kCustomersHaveChanged});
    every_note(Window::WarehouseSupplier, 0x4c2950, {}, [] { g().dialog_value() = 2; g().shown_building() = building(sim::BuildingType::Supplier); }, more);
    same("deliveries of yesterday", [] {
        g().shown_building() = building(sim::BuildingType::Supplier);
        for (int32_t s = 0; s < 5; ++s) for (int32_t c = 0; c < 6; ++c) g().played_city().suppliers()[s].delivered_yesterday[c] = s * c * 7;
        const auto open = [] { open_page(Window::WarehouseSupplier, 0x4c2950); };
        open();
        for (int i = 0; i < 7; ++i) send(Window::WarehouseSupplier, open, {9140, gui::Note::Button, 1});
    });
}
TEST_F(ObjectViews, RivalWarehouse) {
    start(kMain);
    crimes(Window::SelectedRivalWarehouse, 0x4be490, {}, [] {
        for (int n = 0; sim::Company* const c = rival(n); ++n) if (c->warehouses().count) {
            g().shown_building() = c->warehouses().at<sim::Warehouse>(0)->building();
            return true;
        }
        return false;
    }, answers({sim::kPeopleHaveMoved, sim::kWarehouseIsGone}));
}

// ---- furniture ------------------------------------------------------------------------------------------------------------------------------------------
static sim::Furniture* piece(sim::Restaurant& r, int32_t kind, int nth = 0) {
    for (int32_t i = 0; i < r.furniture().count; ++i) if (auto* const f = r.furniture().at<sim::Furniture>(i); f->kind() == kind && !nth--) return f;
    return nullptr;
}
TEST_F(ObjectViews, Furniture) {
    start(kMain);
    const auto open = [] { show_own_restaurant(); g().shown_furniture() = piece(*g().shown_restaurant(), 1); open_page(Window::SelectedFurniture, 0x4c3070); };
    same_events(Window::SelectedFurniture, open, answers({sim::kSellEverything, sim::kHourHasPassed, sim::kConditionHasChanged}));
    same("every piece", [&] {
        show_own_restaurant();
        for (int32_t i = 0; i < g().shown_restaurant()->furniture().count; ++i) {
            auto* const f = g().shown_restaurant()->furniture().at<sim::Furniture>(i);
            f->condition() = (i * 13) % 101;
            g().shown_furniture() = f;
            open_page(Window::SelectedFurniture, 0x4c3070);
            record_texts(find(Window::SelectedFurniture));
        }
        send(Window::SelectedFurniture, open, {1469, gui::Note::Button, 1});
    });
    same("taking up and selling", [] {
        show_own_restaurant();
        sim::Restaurant& r = *g().shown_restaurant();
        for (const int32_t kind : {1, 2, 3, 5}) for (const int32_t taken : {1, 0}) for (const addr f : {0x4c2ed0u, 0x4c3000u}) {
            sim::Furniture* const p = piece(r, kind);
            record(p != nullptr);
            if (!p) continue;
            p->taken_by() = taken;
            guest::call(f, {to_guest(p)});
            record(uint32_t(g().placed_type()));
            record(uint32_t(r.furniture().count));
        }
    });
}
TEST_F(ObjectViews, Ovens) {
    start(kMain);
    const auto open = [] { show_own_restaurant(); g().shown_furniture() = piece(*g().shown_restaurant(), 5); if (g().shown_furniture()) open_page(Window::SelectedOven, 0x4c3610); };
    same_events(Window::SelectedOven, open, answers({sim::kStockHasChanged, sim::kPeopleHaveMoved}));
    same("old ovens", [&] {
        open();
        sim::Restaurant& r = *g().shown_restaurant();
        for (int i = 0; sim::Furniture* const f = piece(r, 5, i); ++i) f->condition() = 30 * i;
        for (const int32_t id : {1028, 1028, 1029, 1427, 1480, 1426, 1426, 1426, 1426}) if (find(Window::SelectedOven) && g().shown_furniture()) send(Window::SelectedOven, open, {id, gui::Note::Button, 1});
    });
}
TEST_F(ObjectViews, Pests) {
    start(kMain);
    every_note(Window::Pests, 0x4c5280, {}, show_own_restaurant, answers({sim::kPeopleHaveMoved}));
    for (const uint32_t s : {0u, uint32_t(Rich)}) same(std::format("exterminators, state {}", s), [=] {
        set_state(s);
        show_own_restaurant();
        for (const int32_t id : {8017, 8054, 8017, 8054}) send(Window::Pests, [] { open_page(Window::Pests, 0x4c5280); }, {id, gui::Note::Button, 1});
    });
}

// ---- posters ----------------------------------------------------------------------------------------------------------------------------------------------
TEST_F(ObjectViews, Posters) {
    start(kMain);
    const auto show_poster = [] { g().shown_building() = building(sim::BuildingType::Poster); };
    every_note(Window::PosterAdvertising, 0x4c3a40, {}, show_poster, answers({sim::kChoosePosterStyle, sim::kChoosePosterIngredient, sim::kChooseCompetitor, sim::kChooseAdvertised}));
    same("choices", [&] {
        show_poster();
        const auto open = [] { open_page(Window::PosterAdvertising, 0x4c3a40); };
        click_all(Window::PosterAdvertising, open);
        for (const int32_t line : {0, 1, 4, 12, 40, 86}) for (const int32_t id : {sim::kChoosePosterStyle, sim::kChoosePosterIngredient, sim::kChooseCompetitor}) {
            if ((id == sim::kChoosePosterStyle && line > 12) || (id == sim::kChooseCompetitor && line && !g().company_or_none(line))) continue;
            g().dialog_position() = line;
            send(Window::PosterAdvertising, open, {id, gui::Note::Answer, 1});
        }
        for (const int32_t id : {1299, 1301, 1301, 1302, 1302, 1302, 1304, 1304, 1304, 1304, 1090, 1092, 1092}) send(Window::PosterAdvertising, open, {id, gui::Note::Button, 1});
    });
    for (const bool is_own : {true, false}) for (const uint32_t s : {uint32_t(Rich), 0u}) same(std::format("rented posters {} {}", is_own, s), [=] {
        set_state(s);
        show_poster();
        sim::Building& b = *g().shown_building();
        open_page(Window::PosterAdvertising, 0x4c3a40);
        guest::call(find(Window::PosterAdvertising)->handler, {to_guest(find(Window::PosterAdvertising)), 1305, 1, 1});
        sim::Company& owner = is_own ? own() : *rival();
        auto* const c = own().campaigns().at<sim::Object>(own().campaigns().count - 1);
        if (!is_own) {
            owner.campaigns().add(c);
            own().campaigns().remove_item(to_guest(c));
            b.company() = owner.number();
            c->field<int32_t>(0x0c) = restaurant(&owner)->number();
        }
        for (const int32_t praises : {0, 5, 8, 15}) for (const int32_t ingredient : {0, 7}) for (const int32_t against : {-1, own().number()}) {
            c->field<int32_t>(0x14) = praises;
            c->field<int32_t>(0x18) = ingredient;
            c->field<int32_t>(0x1c) = against;
            open_page(Window::RivalPosterAdvertising, 0x4c47d0);
            record_texts(find(Window::RivalPosterAdvertising));
        }
        click_all(Window::RivalPosterAdvertising, [] { open_page(Window::RivalPosterAdvertising, 0x4c47d0); });
    });
}
} // namespace pc2::live
