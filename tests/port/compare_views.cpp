// The windows' shared code: dialogs, pages, and the questions about the game that they ask.
#include "views.h"
#include <set>
#include "sim/building.h"
#include "sim/company.h"
#include "sim/furniture.h"
#include "sim/map.h"
#include "sim/messages.h"
#include "sim/missions.h"
#include "sim/new_list.h"
#include "sim/person.h"
#include "sim/player.h"
#include "sim/restaurant.h"
#include "sim/texts.h"
#include "sim/window_events.h"

namespace pc2::live {
using sim::Window;
using guest::to_guest;

namespace {
constexpr const char* kSaves[] = {"third-quarter.piz"};

// A list for a dialog, which deletes it.
uint32_t lines(int count) {
    sim::List* const list = sim::new_list();
    for (int i = 0; i < count; ++i) {
        const uint32_t e = guest::call(0x54e221, {0x58});
        guest::thiscall(0x403300, e, {to_guest(std::strcpy(guest::ptr<char>(guest::alloc(32)), std::format("Line {}", i).c_str())), uint32_t(i * 7), i % 3 ? 0xffu : 0xff00u});
        if (i % 2) guest::thiscall(0x4033c0, e, {to_guest(std::strcpy(guest::ptr<char>(guest::alloc(32)), "A second text"))});
        list->add(guest::ptr<void>(e));
    }
    return to_guest(list);
}
} // namespace

// ---- windows ---------------------------------------------------------------------------------------------------------
TEST_F(ViewCompare, Message) {
    start(kSaves[0]);
    same_events(Window::Message, [] { method(0x482b70, 5, words("Title"), words("A longer text of a message."), 0); });
}
TEST_F(ViewCompare, Help) {
    start(kSaves[0]);
    for (const char* file : {"op_sound.txt", "fi_einrichtung.txt"})
        same_events(Window::HelpTopic, [=] { method(0x482d70, 5, words(file), words("Title"), 0); });
}
TEST_F(ViewCompare, SoundOptions) {
    start(kSaves[0]);
    const auto open = [] {
        static uint32_t number;
        const guest::addr w = port::window_functions()[size_t(Window::SoundOptions)].builder;
        const guest::addr room = words("");
        sim::game().page() = guest::ptr<gui::Window>(guest::call(w, {room}));
        number = guest::ref<uint32_t>(room);
        call(0x523d60, {number});
    };
    same_events(Window::SoundOptions, open, {{sim::kLeaveProgram, gui::Note::Answer, 1}, {sim::kHelpWasRead, gui::Note::Answer, 1}});
}

// ---- dialogs -----------------------------------------------------------------------------------------------------------
TEST_F(ViewCompare, Dialogs) {
    start(kSaves[0]);
    same("questions", [] {
        for (const uint32_t state : {0u, 1u}) for (const int32_t letter : {-1, sim::game().messages().all().count ? sim::game().messages().all().at<sim::Message>(0)->element : -1}) {
            method(0x482c40, 11, words("Title"), words("Question?"), 12, 0, letter, state);
            method(0x482c40, 21, words("Title"), words("Another"), 22, 0, -1, 0);   // does nothing
            method(0x482b70, 5, words("Title"), words("Text"), 0);                  // neither does this
            record_state(sim::game().dialog().get());
            record(method(0x482910));
            method(0x482890);
            method(0x482890);
            record_state(sim::game().dialog().get());
        }
    });
    same("text", [] {
        for (const uint32_t first : {0u, 1u}) for (const uint32_t characters : {0u, 1u, 2u, 3u}) {
            method(0x4833b0, first, 11, words("Title"), words("Text"), words("Value"), 12, 0, characters);
            record_state(sim::game().dialog().get());
            method(0x482890);
        }
    });
    same("lists", [] {
        for (const int count : {0, 1, 5, 6, 12, 13, 14, 40}) for (const int marked : {-1, 0, 4, count - 1}) {
            method(0x483210, 11, words("Title"), words("Subtitle"), lines(count), marked, 0);
            record_state(sim::game().dialog().get());
            if (count > 14) method(0x483150, 3);
            method(0x483110, 3);
            method(0x482890);
            method(0x4835c0, 11, words("Title"), words("Text"), lines(count), std::max(marked, 0), 0); // it cannot do without
            record_state(sim::game().dialog().get());
            method(0x483530, count > 7 ? 2 : 0);
            method(0x482890);
        }
    });
}
TEST_F(ViewCompare, Letters) {
    start(kSaves[0]);
    same("letters", [] {
        sim::Game& g = sim::game();
        record(uint32_t(g.messages().all().count));
        for (int turn = 0; turn < 2; ++turn) for (int32_t i = 0; i < g.messages().all().count; ++i) {
            method(0x48b9b0, 1, g.messages().all().at<sim::Message>(i)->element);
            record_state(g.dialog().get());
        }
        while (g.messages().all().count > 0) {
            method(0x48b9b0, 21, g.messages().all().at<sim::Message>(0)->element);
            record_state(g.dialog().get());
        }
        method(0x48b9b0, 5, 1);
    });
    same("offers", [] {
        sim::Missions& m = *sim::game().player(0)->missions();
        for (int32_t i = 0; i < 48; ++i) {
            m.offered_level() = i % 4;
            m.offered_reward() = i % 36;
            m.offered_hours() = i * 11;
            m.offered_punishment() = 1 + i;
            m.offered_task() = i % 13;
            m.must_be_accepted() = uint8_t(i % 2);
            method(0x482930, i);
            record_state(sim::game().dialog().get());
            method(0x482890);
        }
    });
}
TEST_F(ViewCompare, Tutorial) {
    start(kSaves[0]);
    same("tutorial", [] {
        sim::Game& g = sim::game();
        int32_t& step = g.player(0)->tasks()->tutorial_step();
        for (step = 0; step <= 10; ++step) for (const uint32_t opens : {1u, 0u, 1u}) {
            if (step == 10 && !g.tutorial()) step = 0, method(0x482f40, 1), step = 10;
            method(0x482f40, opens);
            record_state(g.tutorial().get());
            for (const uint32_t shown : {0u, 0u, 1u}) {
                method(0x48cae0, shown);
                record(g.tutorial() ? g.tutorial()->shown : 2);
            }
        }
        method(0x4830e0);
        method(0x4830e0);
    });
}

// ---- pages -------------------------------------------------------------------------------------------------------------
TEST_F(ViewCompare, RestaurantPages) {
    start(kSaves[0]);
    same("pages of a restaurant", [] {
        sim::Game& g = sim::game();
        g.shown_restaurant() = nullptr;
        method(0x48cbb0);
        method(0x48cbb0);
        g.view() = 4;
        for (const int32_t page : {1, 2, 3, 4, 5, 6, 7, 8, 9, 11}) {
            g.page_number(4) = page;
            method(0x482b70, 5, words("Title"), words("Text"), 0);
            record(method(0x484270));
            record_state(g.page().get());
            method(0x482880);
        }
    });
}
TEST_F(ViewCompare, TownPages) {
    start(kSaves[0]);
    same("pages of a town", [] {
        sim::Game& g = sim::game();
        method(0x48cbb0);
        const auto open = [&](int32_t view, int32_t page, uint32_t marks) {
            g.view() = view;
            g.page_number(view) = page;
            record(method(0x484650, marks));
            record_state(g.page().get());
            record(uint32_t(g.page_number(1)));
            method(0x482880);
        };
        const int32_t at_start = g.view();
        for (const int32_t view : {1, 2, 3}) for (const int32_t page : {1, 2, 3, 4, 5, 6}) for (const uint32_t marks : {0u, 1u}) {
            g.shown_building() = nullptr;
            if (!marks || view == at_start) open(view, page, marks); // the tabs are those of the view at the start
        }
        for (const int32_t page : {7, 8}) open(1, page, 0);         // without a warehouse the first page opens
        std::set<sim::BuildingType> seen;
        for (int32_t i = 0; i < g.played_city().buildings().count; ++i) {
            auto& b = *g.played_city().buildings().at<sim::Building>(i);
            if (!seen.insert(b.type()).second) continue;
            g.shown_building() = &b;
            open(1, 1, 0);
            b.hours_of_work() = 5;
            open(1, 1, 0);
            b.hours_of_work() = 0;
        }
        record(uint32_t(seen.size()));
    });
}
TEST_F(ViewCompare, ChangesOfTheView) {
    start(kSaves[0]);
    on_guest([] { replace(0x483fd0, record_arguments<4>, 16); });   // the page itself
    same("views", [] {
        sim::Game& g = sim::game();
        method(0x48cbb0);
        for (const int32_t view : {1, 2, 3, 4, 5, 6, 7, 8, 9}) {
            method(0x4850a0, view, view * 3);
            record_state(nullptr);
            record(uint32_t(g.next_view_option()));
        }
        for (int32_t i = 0; i < g.people().count; i += 17) for (const int32_t view : {4, 1, 6}) {
            g.view() = view;
            method(0x48bef0, to_guest(g.person(i)));
            record_state(g.page().get());
            record(to_guest(g.shown_restaurant().get()));
        }
        for (const uint32_t tells : {0u, 1u}) {
            method(0x48cfa0, tells);
            g.shown_restaurant() = nullptr;
            method(0x48cfa0, tells);
            method(0x48cbb0);
        }
    });
}

// ---- parts and questions -------------------------------------------------------------------------------------------------
TEST_F(ViewCompare, Parts) {
    start(kSaves[0]);
    same("parts", [] {
        sim::Game& g = sim::game();
        method(0x48cbb0);
        const guest::addr room = words("");
        const auto open = [&](Window kind) { return guest::call(port::window_functions()[size_t(kind)].builder, {room}); };
        const guest::addr branch = open(Window::BranchInformation);
        for (int32_t stars = 0; stars <= 5; ++stars) {
            g.shown_restaurant()->stars() = stars;
            guest::call(0x48e6d0, {branch});
            record_state(guest::ptr<gui::Window>(branch));
        }
        auto& w = guest::ref<gui::Window>(branch);
        int32_t logo = -1;
        for (int32_t i = 0; i < w.count; ++i) if (w.in_order[i].element->kind == gui::Kind::Picture) logo = w.in_order[i].id;
        for (int32_t c = 0; c < sim::kCompanies; ++c) {
            guest::call(0x4a66d0, {branch, uint32_t(logo), to_guest(g.company_or_none(c))});
            record_state(&w);
        }
        for (int32_t group = -1; group < 9; ++group) for (const int32_t percent : {-5, 0, 3, 4, 50, 99, 100, 130}) for (const uint32_t title : {0u, words("Title")})
            guest::call(0x4a80e0, {branch, 0x207c, uint32_t(group < 8 ? group : 0), uint32_t(percent), title});
    });
}
TEST_F(ViewCompare, Questions) {
    start(kSaves[0]);
    same("questions", [] {
        sim::Game& g = sim::game();
        const guest::addr out = words("");
        for (int32_t i = 0; i < g.furniture_types().count; ++i) {
            auto& t = *g.furniture_types().at<sim::FurnitureType>(i);
            for (const uint32_t place : {0u, out}) record(method(0x489750, t.kind(), t.style(), t.grade(), place));
            record(guest::ref<uint32_t>(out));
        }
        record(method(0x489750, 999, 0, 0, out));
        for (int32_t c = 0; c < sim::kCompanies; ++c) for (int32_t i = 0; i < 6; ++i) record(method(0x489820, c, i));
        for (int32_t role = 0; role < 16; ++role) {
            record(method(0x48a200, role));
            record(method(0x48a270, role));
            for (int32_t job = -1; job < 24; ++job) for (const int32_t company : {-1, 0, 1}) for (const guest::addr f : {0x48a090u, 0x48a130u}) record(method(f, job, role, 0, company));
        }
        for (int32_t i = 0; i < g.people().count; ++i) {     // the places where somebody is, or goes to
            sim::Person& p = *g.person(i);
            const guest::addr place = to_guest(p.building().get());
            for (const int32_t job : {-1, int32_t(p.job())}) for (const guest::addr f : {0x48a090u, 0x48a130u}) if (place) record(method(f, job, uint32_t(p.role()), place, p.hired_by()));
        }
        for (uint32_t group = 0; group < 8; ++group) for (int32_t quality = -20; quality < 120; quality += 3) record(method(0x48c7b0, group, quality));
        const auto attack = [&] {
            for (int32_t i = 0; i < g.people().count; ++i) if (g.person(i)->employee() > 0) record(uint8_t(method(0x48e1a0, 0, to_guest(g.person(i)))));
            for (int32_t c = 0; c < sim::kCompanies; ++c) if (sim::Company* const company = g.company_or_none(c))
                for (int32_t i = 0; i < company->restaurants().count; ++i) record(uint8_t(method(0x48e1a0, to_guest(company->restaurants().at<sim::Restaurant>(i)->building().get()), 0)));
        };
        record(uint8_t(method(0x48e1a0, 0, 0)));
        attack();
        g.company(1)->protects()[g.own_player_company()] = 1;
        attack();
        const sim::List& own = g.company(g.own_company())->restaurants();
        for (int32_t i = 0; i < own.count; ++i) for (const uint32_t any : {0u, 1u}) for (const guest::addr f : {0x48e720u, 0x48e790u}) {
            own.at<sim::Restaurant>(i)->size() = i % 3;
            record(guest::call(f, {uint32_t(own.at<sim::Restaurant>(i)->number()), any}));
        }
    });
}
} // namespace pc2::live
