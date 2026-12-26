// The windows' shared code: dialogs, pages, and the questions about the game that they ask.
#include "saved_files.h"
#include "views.h"
#include "runtime/internal.h"
#include "sim/gui_text.h"
#include <bit>
#include <random>
#include <set>
#include "sim/building.h"
#include "sim/city.h"
#include "sim/clock.h"
#include "sim/company.h"
#include "sim/figure.h"
#include "sim/furniture.h"
#include "sim/map.h"
#include "sim/map_picture.h"
#include "sim/screen.h"
#include "sim/messages.h"
#include "sim/missions.h"
#include "sim/new_list.h"
#include "sim/person.h"
#include "sim/player.h"
#include "sim/recipe.h"
#include "sim/restaurant.h"
#include "sim/score.h"
#include "sim/warehouse.h"
#include "sim/texts.h"
#include "sim/view_town_ports.h"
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
class ViewPages : public ViewCompare {
protected:
    // The user of the save has none, but the pages about guards and criminals need them.
    static void give_headquarters() {
        sim::Game& g = sim::game();
        sim::List& buildings = g.played_city().buildings();
        sim::Building* b = buildings.at<sim::Building>(0);
        for (int32_t i = 0; i < buildings.count; ++i) if (buildings.at<sim::Building>(i)->type() == sim::BuildingType::Headquarters) b = buildings.at<sim::Building>(i);
        b->company() = g.own_player_company();
        g.company(g.own_company())->headquarters() = b;
    }
    static void every_page(guest::addr f, int32_t view, Window tabs, std::initializer_list<int32_t> pages);
    static bool can_be_clicked(sim::Person& p) {                // a criminal without an employer is not on the map
        return p.hired_by() != -1 || (p.role() != sim::Role::Gangster && p.role() != sim::Role::Thug && p.role() != sim::Role::Courier);
    }
    static void record_windows() {
        const auto& m = guest::ref<gui::MenuSystem>(menu);
        for (int32_t i = 0; i < m.count; ++i) {
            const gui::Window* const w = m.windows[i].get();
            if (!w) continue;
            Hash h;
            for (const int32_t v : {w->number, w->area.left, w->area.top, w->area.right, w->area.bottom, w->shown, w->count, int32_t(w->handler)}) h.add(uint32_t(v));
            for (int32_t k = 0; k < w->count; ++k) {
                gui::Element& e = *w->in_order[k].element;
                for (const int32_t v : {e.id, int32_t(e.kind), e.visible, e.locked, e.area.left, e.area.top, e.area.right, e.area.bottom}) h.add(uint32_t(v));
                if (e.kind == gui::Kind::Text) if (const char* const t = static_cast<gui::Text&>(e).text.get()) h.add_bytes(t, std::strlen(t));
                if (e.kind == gui::Kind::Picture) if (const auto* const p = const_cast<gui::Window*>(w)->picture(e.id)) h.add_bytes(p->name, std::strlen(p->name));
            }
            record(h.value());
        }
    }
    static void click(int32_t view, uint32_t building, uint32_t person, uint32_t furniture) {
        sim::Game& g = sim::game();
        g.view() = view;
        for (const uint32_t again : {0u, 1u}) {
            record(method(0x483fd0, building, person, furniture, again));
            record(uint32_t(g.subject()));
            record(uint32_t(g.view()));
            record_state(g.page().get());
        }
    }
};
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
            m.level() = i % 4;
            m.mission() = sim::Mission(i % 36);
            m.hours_left() = i * 11;
            m.reward() = sim::Reward(1 + i);
            m.giver() = i % 13;
            m.accepted() = uint8_t(i % 2);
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
// Opens every page that a view has. The numbers are those of the game's tabs.
void ViewPages::every_page(guest::addr f, int32_t view, Window tabs, std::initializer_list<int32_t> pages) {
    sim::Game& g = sim::game();
    g.view() = view;
    method(0x48cbb0);
    g.tabs() = guest::ptr<gui::Window>(guest::call(port::window_functions()[size_t(tabs)].builder, {words("")}));
    for (const int32_t page : pages) {
        g.page_number(view) = page;
        method(0x482b70, 5, words("Title"), words("Text"), 0);
        // Without a page the original returns the address of the game, native code 0. The caller shows the window with that number: there is none.
        const uint32_t number = method(f);
        const auto& windows = guest::ref<gui::MenuSystem>(menu);
        record(windows.find(int32_t(number)) ? number : uint32_t(-1));
        record_state(g.page().get());
        method(0x482880);
        method(0x482890);
    }
}
// The page about the restaurant closes, and the first one of the town opens. What else happens then is compared in compare_company_game.cpp.
TEST_F(ViewCompare, RestaurantGivenUp) {
    start(kSaves[0]);
    for (const int32_t page : {3, 0x15, 0x1a}) for (const bool shown : {false, true})
        same(std::format("restaurant given up, page {}, shown {}", page, shown), [=] {
            sim::Game& g = sim::game();
            sim::Company& c = *g.company(g.own_player_company());
            record(uint32_t(c.restaurants().count));
            auto* const r = c.restaurants().at<sim::Restaurant>(0);
            g.view() = 1;
            g.shown_restaurant() = shown ? r : nullptr;
            g.page_state() = page;
            method(0x486f30, guest::to_guest(r));
            gui::Window* const w = g.page().get();
            record_state(w);
            record(uint32_t(g.page_number(1)));
            record(uint32_t(g.last_page_number(1)));
            if (!w) return;
            for (int32_t i = 0; i < w->count; ++i) {
                const gui::Element& e = *w->in_order[i].element;
                for (const int32_t n : {e.id, int32_t(e.kind), e.x, e.y}) record(uint32_t(n));
            }
        });
}
TEST_F(ViewPages, Rival) {
    start(kSaves[0]);
    same("pages of a rival", [] {
        sim::Game& g = sim::game();
        give_headquarters();
        g.shown_restaurant() = g.company(1)->restaurants().at<sim::Restaurant>(0);
        every_page(0x4844c0, 4, Window::RivalTabs, {1, 2, 3, 4, 5, 6, 7, 8});
    });
}
TEST_F(ViewPages, Headquarters) {
    start(kSaves[0]);
    same("pages of the headquarters", [] { give_headquarters(); every_page(0x4848b0, 5, Window::HeadquartersTabs, {1, 2, 4, 5, 6, 7, 8, 9, 10}); });
}
TEST_F(ViewPages, Administration) {
    start(kSaves[0]);
    same("pages of the administration", [] { every_page(0x484a90, 6, Window::AdministrationTabs, {1, 2, 4, 5, 6, 8, 9, 12}); });
}
TEST_F(ViewPages, Recipes) {
    start(kSaves[0]);
    same("pages of the recipes", [] {
        sim::Company& own = *sim::game().company(sim::game().own_company());
        guest::ref<guest::addr>(0x57cda0) = guest::ref<guest::addr>(to_guest(&own) + 0x1d4) = to_guest(own.recipes().at<sim::Recipe>(0)); // for a contest; the one that is edited
        every_page(0x484c50, 7, Window::RecipeTabs, {1, 2, 3, 4, 5, 8, 10});
    });
}
TEST_F(ViewPages, Statistics) {
    start(kSaves[0]);
    for (const int32_t page : {1, 2, 3, 4, 5}) same(std::format("page {} of the statistics", page), [=] { every_page(0x484de0, 8, Window::StatisticsTabs, {page}); });
    for (int32_t topic = 0; topic < 4; ++topic) same(std::format("topic {} of the glossary", topic), [=] {
        sim::game().glossary_topic() = topic;
        every_page(0x484de0, 8, Window::StatisticsTabs, {6});
    });
}
TEST_F(ViewPages, Options) {
    start(kSaves[0]);
    for (const int32_t files : {0, 5}) same(std::format("pages of the options, {} saved games", files), [=] {
        serve_files(files);
        every_page(0x484f60, 9, Window::OptionTabs, {1, 2, 3, 4, 5});
    });
}
// Every kind of building, person and furniture that there is, clicked in every view that shows it.
TEST_F(ViewPages, Buildings) {
    start(kSaves[0]);
    same("clicked buildings", [] {
        sim::Game& g = sim::game();
        give_headquarters();
        std::set<std::pair<sim::BuildingType, int>> seen;
        for (int32_t i = 0; i < g.played_city().buildings().count; ++i) {
            auto& b = *g.played_city().buildings().at<sim::Building>(i);
            if (!seen.insert({b.type(), b.company() == g.own_player_company() ? 0 : b.company() == -1 ? 1 : 2}).second) continue;
            for (const int32_t view : {1, 2, 3}) click(view, to_guest(&b), 0, 0);
            if (b.type() != sim::BuildingType::Restaurant && b.type() != sim::BuildingType::Warehouse) continue;
            b.next_type() = b.type();
            b.next_sprite() = b.sprite_from(b.type() == sim::BuildingType::Restaurant ? sim::building_sprite::kRestaurant : sim::building_sprite::kWarehouse);
            b.hours_of_work() = 5;
            click(1, to_guest(&b), 0, 0);
            b.hours_of_work() = 0;
        }
        record(uint32_t(seen.size()));
    });
}
TEST_F(ViewPages, People) {
    start(kSaves[0]);
    same("clicked people", [] {
        sim::Game& g = sim::game();
        std::set<std::pair<sim::Role, int>> seen;
        for (int32_t i = 0; i < g.people().count; ++i) {
            sim::Person& p = *g.person(i);
            if (p.is_dead() || !can_be_clicked(p) || !seen.insert({p.role(), p.hired_by() == g.own_player_company() ? 0 : p.hired_by() == -1 ? 1 : 2}).second) continue;
            for (const int32_t view : {1, 3}) click(view, 0, to_guest(&p), 0);
            record(method(0x483c90, uint32_t(p.role()), 0));
            record(method(0x483c90, uint32_t(p.role()), 1));
        }
        record(uint32_t(seen.size()));
        for (int32_t i = 0; i < 6; ++i) record(method(0x482840, i));
    });
}
TEST_F(ViewPages, FurnitureOfTheRestaurant) {
    start(kSaves[0]);
    same("clicked furniture", [] {
        sim::Game& g = sim::game();
        method(0x48cbb0);
        std::set<int32_t> seen;
        for (int32_t i = 0; i < g.shown_restaurant()->furniture().count; ++i) {
            auto& f = *g.shown_restaurant()->furniture().at<sim::Furniture>(i);
            if (seen.insert(f.kind()).second) click(4, 0, 0, to_guest(&f));
        }
        record(uint32_t(seen.size()));
    });
}
TEST_F(ViewPages, RestaurantThatIsExtended) {
    start(kSaves[0]);
    same("extended restaurant", [] {
        sim::Game& g = sim::game();
        method(0x48cbb0);
        sim::Building& b = *g.shown_restaurant()->building();
        g.shown_restaurant()->closed() = 1;
        b.next_type() = b.type();                               // as the city sets it when the work begins
        b.next_sprite() = b.sprite_from(sim::building_sprite::of_size(sim::building_sprite::kRestaurant, 1));
        b.hours_of_work() = 5;
        g.view() = 4;
        g.page_number(4) = 9;
        record(method(0x484270));
        record_state(g.page().get());
        for (const uint32_t before : {4u, 1u}) method(0x483c40, before);
        record(uint32_t(bool(g.page())) + bool(g.main_window()) * 2u);
    });
}

TEST_F(ViewPages, ChangesOfTheView) {
    start(kSaves[0]);
    same("views", [] {
        sim::Game& g = sim::game();
        method(0x48cbb0);
        for (const int32_t view : {1, 2, 3, 4, 5, 6, 7, 8, 9}) {
            method(0x4850a0, view, view * 3);
            record_state(nullptr);
            record(uint32_t(g.next_view_option()));
        }
        for (int32_t i = 0; i < g.people().count; i += 17) for (const int32_t view : {4, 1, 6}) {
            if (!can_be_clicked(*g.person(i))) continue;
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

// The window of a restaurant with everything that can happen in it.
class RestaurantWindow : public ViewPages {
protected:
    static void open() {
        sim::Game& g = sim::game();
        g.view() = 4;
        method(0x48cbb0);
        g.shown_person() = nullptr;
        g.shown_furniture() = nullptr;
        sim::Company& own = *g.company(g.own_company());        // has only one; it gets those of a rival
        for (int32_t i = 0; i < g.company(1)->restaurants().count; ++i) {
            auto* const r = g.company(1)->restaurants().at<sim::Restaurant>(i);
            r->number() = own.restaurants().add(r);
            r->company() = own.number();
        }
        g.tabs() = guest::ptr<gui::Window>(guest::call(port::window_functions()[size_t(Window::BranchTabs)].builder, {words("")}));
        if (!g.page()) method(0x484270);
        const guest::addr w = guest::call(port::window_functions()[size_t(Window::BranchScreen)].builder, {words("")});
        g.main_window() = guest::ptr<gui::Window>(w);
        guest::call(0x48e800, {w});
        method(0x488a10, 0);
    }
};
TEST_F(RestaurantWindow, Buttons) {
    start(kSaves[0]);
    same("buttons", [] {
        sim::Game& g = sim::game();
        open();
        sim::Company& own = *g.company(g.own_company());
        gui::Window& w = *g.main_window();
        const auto tell = [&](int32_t id, gui::Note note, uint32_t value) {
            guest::call(w.handler, {to_guest(&w), uint32_t(id), uint32_t(note), value});
            record(uint32_t(g.next_view()));
            record(uint32_t(g.page_number(4)));
            record(uint32_t(g.shown_restaurant()->number()));
            record_state(g.page().get());
        };
        record(uint32_t(own.restaurants().count));
        for (const int32_t page : {1, 8, 9, 2}) for (const uint8_t closed : {0, 1}) {
            for (const int32_t id : {1013, 1014, 1036, 1018, 1019, 1020, 1021, 1022, 999}) {
                g.shown_restaurant()->closed() = closed && page == 9;
                sim::Building& b = *g.shown_restaurant()->building();
                b.next_type() = b.type();
                b.next_sprite() = b.sprite_from(sim::building_sprite::kRestaurant);
                g.page_number(4) = page;
                if (id == 1014 && page == 2) g.shown_person() = g.person(3);
                if (id == 1013 && page == 2) g.shown_furniture() = g.shown_restaurant()->furniture().at<sim::Furniture>(0);
                tell(id, gui::Note::Button, 0);
                method(0x482890);
            }
        }
        for (int32_t i = 0; i < own.restaurants().count; ++i) {
            g.shown_restaurant() = own.restaurants().at<sim::Restaurant>(i);
            guest::call(0x48f860, {guest::call(port::window_functions()[size_t(Window::BranchExpansion)].builder, {words("")})});
        }
    });
}
TEST_F(RestaurantWindow, Answers) {
    start(kSaves[0]);
    for (const int32_t answer : {2, 9, 13, 54, 81, 102, 119, 120, 121, 124, 130, 137, 140, 143, 154, 155}) same(std::format("answer {}", answer), [answer] {
        sim::Game& g = sim::game();
        open();
        gui::Window& w = *g.main_window();
        for (const int32_t page : {1, 8, 2, 11}) for (const int32_t view : {4, 1}) {
            g.view() = view;
            g.page_number(4) = page;
            g.dialog_value() = g.company(g.own_company())->restaurants().count - 1;
            if (answer == 81) g.shown_person() = page == 2 ? g.person(3) : nullptr;
            uint32_t value = 0;
            if (answer == 102) value = to_guest(g.company(g.own_company())->recipes().at<sim::Recipe>(0));
            if (answer >= 120 && answer <= 130) value = to_guest(g.shown_restaurant()->building().get());
            guest::call(w.handler, {to_guest(&w), uint32_t(sim::answer(answer)), uint32_t(gui::Note::Answer), value});
            for (const int32_t v : {g.next_view(), g.page_number(4), g.page_number(5), g.view()}) record(uint32_t(v));
            record(to_guest(g.shown_building().get()));
            record_state(g.page().get());
        }
        g.page_number(4) = 11;
        g.view() = 4;
        guest::call(w.end_function, {to_guest(&w)});
        record(uint32_t(g.page_number(4)));
    });
}
TEST_F(RestaurantWindow, Mouse) {
    start(kSaves[0]);
    same("mouse", [] {
        sim::Game& g = sim::game();
        open();
        gui::Window& w = *g.main_window();
        const guest::addr mouse = guest::alloc(16);
        const auto tell = [&](int32_t id, gui::Note note, uint32_t value) { guest::call(w.handler, {to_guest(&w), uint32_t(id), uint32_t(note), value}); };
        std::set<int32_t> found;
        for (int32_t tool = 0; tool < 3; ++tool) for (const int32_t state : {0, 11}) for (int32_t y = 20; y < 500; y += 24) for (int32_t x = 20; x < 780; x += 36) {
            guest::ref<int32_t>(0x56adec) = tool;
            g.page_state() = state;
            guest::ref<int32_t>(mouse) = x;
            guest::ref<int32_t>(mouse + 4) = y;
            if (tool || state) {                                // the pages open only once for each kind of thing
                g.shown_person() = nullptr;
                const guest::addr hit = guest::thiscall(0x47de40, to_guest(g.shown_restaurant().get()), {uint32_t(x), uint32_t(y)});
                if (guest::ref<uint8_t>(hit) != 3 || !found.insert(int32_t(guest::ref<uint32_t>(hit + 4)) * 8 + tool * 2 + (state == 11)).second) continue;
            }
            tell(42, gui::Note::GraphicLeftPress, mouse);
            record(uint32_t(g.subject()));
            record(to_guest(g.shown_person().get()));
            record(to_guest(g.shown_furniture().get()));
        }
        record(uint32_t(found.size()));
        g.placed_type() = 2;
        tell(42, gui::Note::GraphicLeftPress, mouse);
        for (const gui::Note n : {gui::Note::GraphicLeftPress, gui::Note::GraphicLeftRelease, gui::Note::GraphicMove, gui::Note::GraphicRightPress, gui::Note::GraphicRightRelease}) tell(45, n, mouse);
        for (const gui::Note n : {gui::Note::WindowShow, gui::Note::WindowHide}) tell(-1, n, 0);
        for (int32_t id = 7000; id < 7012; ++id) if (id < 7000 + g.messages().all().count) for (const gui::Note n : {gui::Note::Button, gui::Note::RightButtonUp, gui::Note::EndRightClick}) tell(id, n, 0);
    });
}

TEST_F(ViewPages, Search) {
    start(kSaves[0]);
    same("names", [] {
        sim::Game& g = sim::game();
        method(0x48bae0);
        record_state(g.dialog().get());
        method(0x482890);
        for (const char* name : {"a", "Mill", "xyzzy", "berg", ""}) {
            const guest::addr typed = words(name);
            method(0x48bb70, typed);
            record(uint32_t(g.dialog_list() ? g.dialog_list()->count : -1));
            for (int32_t i = 0; g.dialog_list() && i < g.dialog_list()->count; ++i) record(g.dialog_list()->at<sim::ListEntry>(i)->value);
            record_state(g.dialog().get());
            method(0x482890);
        }
        method(0x48bb70, words(g.person(40)->name()));          // perhaps the only one
        record(to_guest(g.shown_person().get()));
        method(0x482890);
    });
    same("people and places", [] {
        sim::Game& g = sim::game();
        std::set<sim::Role> seen;
        for (int32_t i = 0; i < g.people().count; ++i) {
            sim::Person& p = *g.person(i);
            if (p.is_dead() || !seen.insert(p.role()).second) continue;
            for (const int32_t condition : {0, 1}) {
                p.condition() = sim::Condition(condition);
                g.view() = 1;
                g.dialog_value() = i;
                method(0x48bda0);
                record(uint32_t(g.subject()));
                record(to_guest(g.shown_person().get()));
                record_state(g.page().get());
                method(0x482890);
            }
        }
        record(uint32_t(seen.size()));
        for (const int32_t view : {4, 1}) {
            g.view() = view;
            method(0x48a4c0, 0);
            for (int32_t i = 0; g.dialog_list() && i < g.dialog_list()->count; ++i) record(g.dialog_list()->at<sim::ListEntry>(i)->place);
            record_state(g.dialog().get());
            method(0x482890);
        }
        g.dialog_value() = 1;
        for (const int32_t company : {0, -1, 1, 5}) {
            method(0x48c160, company);
            record(uint32_t(g.own_company()));
            record(uint32_t(g.user()));
            record(uint32_t(g.next_view()));
        }
    });
    same("failures", [] {
        sim::Game& g = sim::game();
        for (int turn = 0; turn < 2; ++turn) method(0x48d420, words("What happened"), words("Title"));
        record_state(g.dialog().get());
        method(0x482890);
        method(0x48d4c0, words("What happened"), words("Title"));
        record(uint32_t(guest::ref<gui::MenuSystem>(menu).count));
    });
}
TEST_F(ViewCompare, BestScores) {
    start(kSaves[0]);
    same("scores", [] {
        sim::Game& g = sim::game();
        const guest::addr best = guest::alloc(32);
        std::mt19937 random(11);
        for (int turn = 0; turn < 12; ++turn) {
            for (uint32_t c = 0; c < 6; ++c) guest::ref<guest::addr>(best + 4 * c) = 0;
            method(0x48d530, best);
            for (uint32_t c = 0; c < 6; ++c) if (const guest::addr s = guest::ref<guest::addr>(best + 4 * c)) for (uint32_t i = 0; i < 0x1a0; i += 4) record(guest::ref<uint32_t>(s + i));
            for (int32_t c = 0; c < sim::kCompanies; ++c) if (sim::Company* const company = g.company_or_none(c)) for (int32_t i = 0; i < company->scores().count; ++i)
                for (uint32_t k = 0; k < 0x1a0; k += 4) guest::ref<int32_t>(to_guest(company->scores().at<void>(i)) + k) = int32_t(random() % 40'000) - (turn % 3 ? 0 : 20'000);
        }
        record(guest::call(0x48d3a0));
        for (int32_t d = 0; d < 12; ++d) {
            guest::ref<int32_t>(0x57bb24) = d;
            record(guest::call(0x48d3a0));
        }
        record(method(0x489b10));
        for (const guest::addr f : {0x48b3c0u, 0x48b3f0u}) {
            method(f, best, best + 4);
            record(guest::ref<uint32_t>(best));
            record(guest::ref<uint32_t>(best + 4));
        }
    });
}

// Every place in the restaurants with most people, for some types of furniture.
TEST_F(ViewPages, PlacingFurniture) {
    start(kSaves[0]);
    for (int32_t company = 0; company < 3; ++company) same(std::format("placing, company {}", company), [company] {
        sim::Game& g = sim::game();
        sim::Company* const c = g.company_or_none(company);
        if (!c || !c->restaurants().count) return record(0);
        sim::Restaurant* r = c->restaurants().at<sim::Restaurant>(0);
        for (int32_t i = 1; i < c->restaurants().count; ++i)
            if (auto* const other = c->restaurants().at<sim::Restaurant>(i); other->building()->visitors().count > r->building()->visitors().count) r = other;
        sim::Map& map = *r->map();
        g.view() = 4;
        g.page_number(4) = 3;
        g.shown_restaurant() = r;
        g.shown_map() = &map;
        record(uint32_t(r->building()->visitors().count));
        g.placed_variant() = 0;
        Hash results;
        int32_t good_column = -1, good_row = -1;
        const auto can_stand = [&](int32_t x, int32_t y, uint32_t people, uint32_t is_cell, int32_t mx, int32_t my) {
            g.can_be_placed() = 7;
            const uint32_t can = method(0x489180, x, y, people, is_cell, mx, my);
            results.add(can);
            results.add(uint32_t(g.can_be_placed()));
            if (can && is_cell) good_column = x, good_row = y;
        };
        int types = 0;
        g.placed_type() = -1;
        can_stand(5, 5, 0, 1, -1, -1);
        std::set<int32_t> kinds;
        for (int32_t t = 0; t < g.furniture_types().count; ++t) {
            if (!kinds.insert(g.furniture_types().at<sim::FurnitureType>(t)->kind()).second) continue;
            g.placed_type() = t;
            ++types;
            const bool checks_people = types == 1;          // that looks for ways, which takes long
            for (int32_t row = -1; row <= map.rows(); row += checks_people ? 7 : 2) for (int32_t column = -1; column <= map.columns(); column += checks_people ? 9 : 1) can_stand(column, row, checks_people, 1, -1, -1);
            for (int32_t y = -10; y < 640; y += 90) for (int32_t x = -10; x < 840; x += 110) {
                can_stand(x, y, 0, 0, 0, 0);
                can_stand(9, 9, 0, 1, x, y);
            }
            record(results.value());
            for (int32_t turn = 0; turn < 5; ++turn) {
                method(0x489b60);
                record(uint32_t(g.placed_direction()));
                record(method(0x4893a0, 9, 0));
                map.view_x() += turn * 4;
                record(method(0x4893a0, 10, 0));
                record(uint32_t(map.ghost_sprite()));
                record(uint32_t(g.placed_direction()));
            }
        }
        for (const int32_t note : {8, 9, 10}) for (const int32_t view : {1, 4}) for (const int32_t page : {3, 5}) for (const int32_t state : {0, 11}) {
            g.view() = view;
            g.page_number(4) = page;
            g.page_state() = state;
            record(method(0x4893a0, note, 0));
        }
        record(uint32_t(types));
        for (int32_t i = 0; i < r->furniture().count; ++i) {
            auto* const f = r->furniture().at<sim::Furniture>(i);
            record(guest::call(0x489ea0, {to_guest(r), to_guest(f)}));
            if (i % 9 == 0) record(method(0x489bc0, to_guest(r), to_guest(f)));
        }
        record(uint32_t(good_column));
        for (const bool has_restaurant : {true, false}) {
            if (good_column < 0) break;
            const guest::addr cells = guest::thiscall(0x4f2ac0, to_guest(&map), {to_guest(g.furniture_types().at<void>(g.placed_type())), uint32_t(good_column), uint32_t(good_row)});
            if (!has_restaurant) g.shown_restaurant() = nullptr;
            record(method(0x489c50, cells));
            record(method(0x489e20, cells));
        }
    });
}

// The map in the main window of the running game.
TEST_F(ViewPages, MapView) {
    start(kSaves[0]);
    same("views", [] {
        sim::Game& g = sim::game();
        sim::Map& town = *g.played_city().map();
        const auto look = [&] {
            sim::Map* const m = g.shown_map().get();
            for (const int32_t v : {g.view_height(), g.town_height(), g.shows_room(), int32_t(bool(g.background())), m ? m->wanted_view_x() : 0, m ? m->wanted_view_y() : 0, m ? m->changed() : 0}) record(uint32_t(v));
        };
        const guest::addr w = guest::call(port::window_functions()[size_t(Window::TownScreen)].builder, {words("")});
        method(0x4859c0, w);
        const guest::addr small = guest::thiscall(0x528040, menu, {uint32_t(g.small_map_number()), 0});
        record(small != 0);
        const auto pixels_of_small_map = [&] {
            auto* const canvas = guest::ref<gui::Window>(small).canvas(99'999);
            Hash h;
            const guest::addr sprite = canvas->sprite.value;
            h.add_bytes(guest::ptr(guest::ref<guest::addr>(sprite + 0x2c)), 128 * 128 * 2);
            record(h.value());
        };
        for (const int32_t height : {0, 1, 2, 3, -1}) {
            method(0x485a80, height);
            look();
            method(0x488db0, to_guest(&town));
            look();
            pixels_of_small_map();
        }
        for (const int32_t hides : {0, 1}) for (const int32_t x : {-9'999, 0, 700, 1'800, 99'999}) for (const int32_t y : {-9'999, 0, 900, 99'999}) {
            g.small_map_is_plain() = hides;
            method(0x48b8a0, to_guest(&town), x, y);
            look();
            pixels_of_small_map();
        }
        for (int32_t c = 0; c < 3; ++c) if (sim::Company* const company = g.company_or_none(c); company && company->restaurants().count) for (const uint8_t closed : {0, 1}) for (const int32_t size : {0, 2}) {
            sim::Restaurant& r = *company->restaurants().at<sim::Restaurant>(0);
            const int32_t was = r.size();
            r.closed() = closed;
            r.size() = size;
            g.shown_restaurant() = &r;
            method(0x488de0, to_guest(&r));
            look();
            record(method(0x485820, to_guest(r.map().get())));
            r.size() = was;
        }
        for (const float least : {0.0f, 0.3f, 0.777f, 1.0f}) {
            method(0x485700, std::bit_cast<uint32_t>(least));
            for (uint8_t hour = 0; hour < 24; ++hour) {
                g.clock().hour = hour;
                g.clock().shown_step = uint8_t(hour % 12);
                record(method(0x485820, to_guest(&town)));
                record(guest::ref<uint32_t>(0x585518));
                record(uint32_t(g.light(hour)));
            }
        }
        for (const int32_t memory : {32, 64, 65, 128}) for (const int32_t video : {7, 8}) {
            g.memory_mb() = memory;
            g.video_memory_mb() = video;
            record(method(0x485ac0));
        }
        method(0x4858a0, 0);
        look();
        method(0x4858a0, to_guest(&town));
        method(0x48cb30);
        record(uint32_t(guest::ref<gui::Window>(small).count));
        const guest::addr counts = guest::alloc(32);
        for (int32_t i = 0; i < g.played_city().buildings().count; i += 23) for (const int32_t distance : {60, 300, 900}) {
            method(0x48d2b0, to_guest(g.played_city().buildings().at<void>(i)), distance, counts);
            for (uint32_t k = 0; k < 8; ++k) record(guest::ref<uint32_t>(counts + 4 * k));
        }
        // Somebody who just goes into a restaurant has no figure for a moment.
        for (const int32_t each : {1, 2, 3, 7}) {
            std::vector<std::pair<sim::Person*, sim::Ptr<sim::Figure>>> hidden;
            for (int32_t i = 0; i < g.people().count; i += each) hidden.emplace_back(g.person(i), std::exchange(g.person(i)->figure(), nullptr));
            for (int32_t i = 0; i < g.played_city().buildings().count; i += 23) {
                method(0x48d2b0, to_guest(g.played_city().buildings().at<void>(i)), 900, counts);
                for (uint32_t k = 0; k < 8; ++k) record(guest::ref<uint32_t>(counts + 4 * k));
            }
            for (auto& [person, figure] : hidden) person->figure() = figure;
        }
        method(0x48d0c0);
        method(0x48d0c0);
        record(uint32_t(g.steps_timer()));
        record(uint32_t(g.drawing_timer()));
    });
    same("backgrounds", [] {
        method(0x4858d0, 0);
        record(uint32_t(bool(sim::game().background())));
        method(0x4858d0, words("no such file.tga"));
        record(uint32_t(bool(sim::game().background())));
    });
    same("automatic saves", [] {
        sim::Game& g = sim::game();
        method(0x48d0c0);
        auto* const saves = guest::ptr<int32_t>(0x57b9f0);
        for (const int32_t minutes : {-1, 5}) for (int32_t i = 0; i < 11; ++i) { // saves twice
            saves[0] = minutes;
            saves[2] = 2;
            g.view() = i == 7 ? 7 : 1;
            method(0x48b570);
            record(uint32_t(saves[1]));
            record(uint32_t(saves[3]));
        }
    // Saving natively leaves another freed block in the heap. That the files are equal is the matter of compare_company_game;
    // here only the times count: the answers and all variables outside the heap.
    }, {.ignore = {{guest::kArenaBase, guest::kArenaEnd - guest::kArenaBase}}});
}

// The picture that the timer draws, and the right button that drags the map.
class MapPicture : public ViewPages {
protected:
    static inline uint32_t control_key;
    struct Recorder final : sim::ScreenHost {
        Picture picture() override { return {}; }
        void show() override {}
        void show(const sim::Rect&) override {}
        void show_pointer(Pointer p) override {
            record(0x400);
            record(p == Pointer::None ? 0 : 0x7f00);
        }
    };
    static void begin() {
        static Recorder host;
        sim::set_screen_host(host);
        guest::ref<guest::addr>(0x55c094) = guest::stdcall_thunk<+[](uint32_t e) { record(e); return 1u; }>("SetEvent");
        guest::ref<guest::addr>(0x55c258) = guest::stdcall_thunk<+[](uint32_t key) { return key == 0x11 ? control_key : 0u; }>("GetAsyncKeyState");
        guest::ref<guest::addr>(0x55c264) = guest::stdcall_thunk<+[](uint32_t, uint32_t message, uint32_t, uint32_t cursor) { record(message); record(cursor); return 1u; }>("PostMessageA");
        guest::ref<guest::addr>(0x55c278) = guest::stdcall_thunk<+[](uint32_t, uint32_t cursor) { return cursor; }>("LoadCursorA");
        control_key = 0;
        sim::Game& g = sim::game();
        const guest::addr w = guest::call(port::window_functions()[size_t(Window::TownScreen)].builder, {words("")});
        g.main_window() = guest::ptr<gui::Window>(w);
        g.view() = 1;
        g.shown_person() = nullptr;
        method(0x4859c0, w);
        method(0x488db0, to_guest(g.played_city().map().get()));
        seed(5);
        // For the place of a hidden figure the original adds what lies on its stack to the part that is drawn again.
        for (sim::Figure* f = g.shown_map()->figures().get(); f; f = f->next().get()) f->flags() &= ~1;
    }
    static void look() {
        sim::Game& g = sim::game();
        sim::Map* const m = g.shown_map().get();
        gui::Window& w = *g.main_window();
        for (const int32_t v : {m->view_x(), m->view_y(), m->wanted_view_x(), m->wanted_view_y(), m->changed(), guest::ref<int32_t>(0x580a50), guest::ref<int32_t>(0x571950), guest::ref<int32_t>(0x571954),
                                int32_t(g.drag()), g.person_was_chosen(), g.next_view(), g.page_number(4), g.last_page_number(4), w.find(8014)->visible, w.find(8015)->visible}) record(uint32_t(v));
        record(to_guest(g.shown_restaurant().get()));
        const auto& m2 = guest::ref<gui::MenuSystem>(menu);
        for (const int32_t v : {m2.changed.left, m2.changed.top, m2.changed.right, m2.changed.bottom, int32_t(m2.event_end)}) record(uint32_t(v));
        const auto* const canvas = w.canvas(42);
        Hash h;
        const guest::addr sprite = canvas->sprite.value;
        h.add_bytes(guest::ptr(guest::ref<guest::addr>(sprite + 0x2c)), size_t(guest::ref<int32_t>(0x571958)) * size_t(guest::ref<int32_t>(0x57195c)) * 2);
        record(h.value());
    }
    static void draw(uint32_t ms = 16) {
        now += ms;
        record(method(0x485140, 0));
        look();
    }
    static void mouse(uint32_t note, int32_t x, int32_t y, int32_t dx = 0, int32_t dy = 0, int32_t id = 42) {
        const guest::addr at = buffer + 0x1c00;
        guest::ref<sim::MouseMove>(at) = {x, y, dx, dy};
        method(0x4894d0, to_guest(sim::game().main_window().get()), id, note, at);
        look();
    }
    static CompareOptions drawing_options() {
        return {.ignore = {}, .timeout_ms = 200'000};
    }
};
TEST_F(MapPicture, HeightsAndPeople) {
    start(kSaves[0]);
    same("heights", [] {
        begin();
        sim::Game& g = sim::game();
        for (const int32_t height : {0, 1, 2, 0, 2, 1, 0}) for (const int32_t view : {1, 4}) {
            g.view() = view;
            g.view_height() = height;
            draw();
            draw();
            g.view_height() = 0;
            draw();
        }
        for (const int32_t c : {0, 1, 2, 3, 4, 5}) if (g.company_or_none(c)) g.company_or_none(c)->shows_ranges() = 1;
        g.shown_map()->changed() = 1;
        draw();
        g.paused() = !g.paused();
        draw();
        g.shown_map() = nullptr;
        record(method(0x485140, 0));
    }, drawing_options());
    same("people", [] {
        begin();
        sim::Game& g = sim::game();
        int32_t inside = 0, outside = 0;
        for (int32_t i = 0; i < g.people().count; ++i) {
            sim::Person& p = *g.person(i);
            if (p.is_dead() || !p.figure() || (p.inside() ? inside : outside) > 6) continue;
            if (p.inside() && (!p.pizzeria() || !g.restaurant(p.pizzeria()->company(), p.pizzeria()->premises()))) continue;
            ++(p.inside() ? inside : outside);
            for (const int32_t next : {0, 1, 4}) for (const int32_t chosen : {1, 0}) {
                g.next_view() = next;
                g.shown_person() = &p;
                g.person_was_chosen() = chosen;
                g.page_number(4) = 3 + i % 5;
                draw();
            }
        }
        record(uint32_t(inside));
        record(uint32_t(outside));
    }, drawing_options());
    same("rooms", [] {
        begin();
        sim::Game& g = sim::game();
        sim::Restaurant& r = *g.company(1)->restaurants().at<sim::Restaurant>(0);
        g.shown_restaurant() = &r;
        g.shown_building() = r.building();
        g.view() = 4;
        for (const uint8_t closed : {0, 1}) for (const int32_t size : {0, 2}) {
            r.closed() = closed;
            r.size() = size;
            method(0x488de0, to_guest(&r));
            record(uint32_t(bool(g.background())));
            draw();
            sim::Person& p = *g.person(0);
            g.shown_person() = &p;
            g.person_was_chosen() = 1;
            draw();
            g.shown_person() = nullptr;
        }
    }, drawing_options());
}
TEST_F(MapPicture, Dragging) {
    start(kSaves[0]);
    for (const int32_t backwards : {0, 1}) for (const uint32_t control : {0u, 0x8000u}) same(std::format("drag {} {}", backwards, control), [backwards, control] {
        begin();
        control_key = control;
        guest::ref<int32_t>(0x57ba08) = backwards;
        sim::Game& g = sim::game();
        constexpr uint32_t kMove = 8, kPress = 9, kRelease = 10;
        std::mt19937 random(9);
        const auto step = [&] { return int32_t(random() % 61) - 30; };
        for (const int32_t height : {0, 1, 2}) {
            g.view_height() = height;
            draw();
            mouse(kMove, 100, 100, 5, 5);                   // nothing is held
            mouse(kPress, 211, 97, 0, 0, 45);               // another element
            mouse(kPress, 211, 97);
            for (int i = 0; i < 12; ++i) {
                mouse(i % 7 == 6 ? 7 : kMove, 300, 275, step(), step());
                for (uint32_t k = random() % 3; k--;) draw(random() % 40);
            }
            draw(0);
            now += 500;
            mouse(kRelease, 300, 275);
            draw();
            for (const uint32_t ms : {50u, 199u, 200u}) for (const int32_t way : {0, 1, 2}) {    // a click without a way shows the buildings
                mouse(kPress, 50, 60);
                if (way) mouse(kMove, 51, 60, way, -(way / 2));
                now += ms;
                mouse(kRelease, 51, 60);
                record(uint32_t(bool(g.dialog())));
                record_state(g.dialog().get());
                method(0x482890);
            }
            g.drag() = sim::Game::Drag::SmallMap;
            mouse(kMove, 1, 1, 4, 4);
            draw();
            mouse(kRelease, 1, 1);
            g.shown_map() = nullptr;
            g.drag() = sim::Game::Drag::Map;
            guest::thiscall(0x4894d0, to_guest(&g), {0, 42, kMove, buffer + 0x1c00});
            g.shown_map() = g.played_city().map();
            g.drag() = sim::Game::Drag::None;
        }
    }, drawing_options());
}
TEST_F(ViewCompare, PricesMessagesAndPeopleWhoGo) {
    start(kSaves[0]);
    same("prices", [] {
        for (const guest::addr f : {0x48d020u, 0x48d070u}) for (int32_t i = -1; i < 6; ++i) record(uint32_t(int32_t(float_call(f, to_guest(&sim::game()), {uint32_t(i)}) * 8)));
    });
    same("messages", [] {
        sim::Game& g = sim::game();
        g.messages().hide(true);                                // a letter on the screen loads its picture, which native code reads in other portions
        const guest::addr title = words("Title"), format = words("%s has %d of %s"), who = words("Somebody"), what = words("something");
        for (int32_t i = 0; i < 14; ++i) {
            const uint32_t building = i % 3 ? to_guest(g.played_city().buildings().at<void>(i)) : 0;
            record(guest::call(0x48bf90, {to_guest(&g), uint32_t(i % 5 - 1), uint32_t(i % 7), uint32_t(i), uint32_t(i * 2), building, title, format, who, uint32_t(i * 100), what}));
            auto* const last = g.messages().all().at<sim::Message>(g.messages().all().live - 1);
            Hash h;
            h.add_bytes(last->text, std::strlen(last->text));
            record(h.value());
        }
    });
    same("people who go", [] {
        sim::Game& g = sim::game();
        const guest::addr w = guest::call(port::window_functions()[size_t(Window::TownScreen)].builder, {words("")});
        g.main_window() = guest::ptr<gui::Window>(w);
        g.main_window()->handler = recorder;
        for (int32_t i = 0; i < g.people().count; i += 7) {
            sim::Person& p = *g.person(i);
            g.shown_person() = i % 2 ? &p : g.person(1);
            g.person_was_chosen() = 0;
            method(0x48c860, to_guest(&p));
            for (const int32_t v : {int32_t(p.role()), int32_t(p.state()), int32_t(p.hidden()), p.inside(), g.person_was_chosen()}) record(uint32_t(v));
            record(to_guest(g.shown_person().get()));
            record(to_guest(p.figure().get()));
        }
    });
}

// From every view to the next one, as the main loop does it. Native code reads maps and pictures without copies on the game's heap, so everything
// that is made afterwards lies somewhere else. The windows are compared by what is in them instead.
TEST_F(ViewPages, ChangeOfViews) {
    start(kSaves[0]);
    struct Change { int32_t view, option, page; };
    static constexpr Change kChanges[] = {{1, 0, 1}, {2, 0, 5}, {3, 0, 2}, {2, 0, 2}, {4, 0, 1}, {4, 0, 10}, {2, 0, 1}, {1, 0, 10}, {1, 0, 3}, {5, 0, 1}, {6, 0, 4}, {7, 0, 3}, {3, 0, 1}, {1, 1, 1}, {4, 1, 1}, {1, 2, 1}, {0, 5, 1}, {9, 0, 1}};
    for (const bool own : {true, false}) same(own ? "views, own restaurant" : "views, restaurant of a rival", [own] {
        sim::Game& g = sim::game();
        g.shown_restaurant() = g.company(own ? g.own_company() : 1)->restaurants().at<sim::Restaurant>(0);
        for (const Change& c : kChanges) {
            g.next_view() = c.view;
            g.next_view_option() = c.option;
            if (c.view && c.view < 8) g.page_number(c.view) = c.page;
            g.shown_person() = c.option == 1 ? g.person(3) : nullptr;
            g.shown_building() = c.option == 2 ? g.played_city().buildings().at<sim::Building>(0) : nullptr;
            method(0x485bb0);
            for (const int32_t v : {g.view(), g.next_view(), g.next_view_option(), g.subject(), int32_t(g.shows_city()), g.shows_room(), int32_t(bool(g.main_window())), int32_t(bool(g.tabs()))}) record(uint32_t(v));
            record(uint32_t(guest::ref<gui::MenuSystem>(menu).count));
            record_state(g.page().get());
            record_windows();
        }
    }, {.ignore = {{0x563000, 0x24000}, {guest::kArenaBase, guest::kArenaEnd - guest::kArenaBase}}, .timeout_ms = 60'000});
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
// What the original does when the thing that a question is about goes away before the user says yes. The last three records are a number before
// the question, after the loss and after the answer. The port drops such an answer, but where messages are delivered: sim::is_too_late().
TEST_F(ViewCompare, AnswersThatComeTooLate) {
    start("third-quarter.piz");
    const auto send = [](int32_t id, gui::Note note) {
        gui::Window* const w = sim::game().page().get();
        guest::call(w->handler, {to_guest(w), uint32_t(id), uint32_t(note), 1});
    };
    const auto original = [](uint32_t from_end) { return int32_t(records[0]->entries[records[0]->count - from_end].value); };
    const auto open_page = [](sim::Restaurant* r, int32_t page) {
        sim::Game& g = sim::game();
        g.shown_restaurant() = r;
        g.view() = 4;
        g.page_number(4) = page;
        if (g.page()) method(0x482880);
        method(0x484270);
    };
    int32_t rows[3][3] = {};
    const auto keep = [&](int at) { for (uint32_t i = 0; i < 3; ++i) rows[at][i] = original(9 - i); };      // six more records follow in same()

    same("dismissing somebody who is gone", [&] {
        constexpr int32_t kDismiss = 1151;
        const sim::List& all = sim::game().company(sim::game().own_company())->restaurants();
        sim::Restaurant* r = all.at<sim::Restaurant>(0);
        for (int32_t i = 0; i < all.count; ++i) if (all.at<sim::Restaurant>(i)->staff().count > r->staff().count) r = all.at<sim::Restaurant>(i);
        open_page(r, 2);
        const int32_t before = r->staff().count;
        send(kDismiss, gui::Note::Button);
        guest::thiscall(0x47a9d0, to_guest(r), {to_guest(r->staff().at<sim::Shift>(0)), 0});
        send(sim::kStaffHasChanged, gui::Note::Answer);
        const int32_t after_loss = r->staff().count;
        send(sim::kDismissEmployee, gui::Note::Answer);
        for (const int32_t n : {before, after_loss, r->staff().count}) record(uint32_t(n));
    });
    keep(0);
    same("giving up a restaurant that is gone", [&] {
        constexpr int32_t kGiveUp = 1103;
        const sim::List& all = sim::game().company(sim::game().own_company())->restaurants();
        const auto closing = [&] {
            int32_t n = 0;
            for (int32_t i = 0; i < all.count; ++i) n += all.at<sim::Restaurant>(i)->pending_change() != 0;
            return n;
        };
        // The save has only one. The second one is taken from the competitor.
        sim::Company &own = *sim::game().company(sim::game().own_company()), &rival = *sim::game().company(1);
        auto* const second = rival.restaurants().at<sim::Restaurant>(0);
        rival.restaurants().remove_item(to_guest(second));
        second->company() = second->building()->company() = own.number();
        second->building()->premises() = second->number() = own.restaurants().add(second);
        open_page(all.at<sim::Restaurant>(0), 1);
        const int32_t before = closing();
        send(kGiveUp, gui::Note::Button);
        method(0x486f30, to_guest(all.at<sim::Restaurant>(0)));
        const int32_t after_loss = closing();
        send(sim::kRestaurantGivenUp, gui::Note::Answer);
        for (const int32_t n : {before, after_loss, closing()}) record(uint32_t(n));
    });
    keep(1);
    same("building where somebody else already builds", [&] {
        sim::Game& g = sim::game();
        sim::City& city = g.played_city();
        sim::Building& b = *city.random_building(sim::BuildingType::Residence, nullptr, false);
        g.view() = 1;
        g.shown_building() = &b;
        if (g.page()) method(0x482880);
        const guest::addr w = guest::call(port::window_functions()[size_t(Window::ConstructBuilding)].builder, {words("")});
        guest::call(0x4a5420, {w});
        g.page() = guest::ptr<gui::Window>(w);
        auto& state = sim::town_view_state().site;
        g.company(g.own_company())->money() = 1'000'000;
        state.cost = 1000;
        state.chosen = 1;                                   // a warehouse
        const int32_t before = b.company();
        city.start_work(b, sim::Work::Warehouse, 1, sim::BuildingType::Any, -1);
        const int32_t after_loss = b.company();
        send(sim::kBuild, gui::Note::Answer);
        for (const int32_t n : {before, after_loss, b.company()}) record(uint32_t(n));
    });
    keep(2);
    const auto [before, one_left, two_left] = rows[0];
    EXPECT_EQ(one_left, before - 1);
    EXPECT_EQ(two_left, before - 2) << "the original dismissed somebody else in his place";
    EXPECT_EQ(rows[1][1], 0);
    EXPECT_EQ(rows[1][2], 1) << "the original gave up the other restaurant";
    EXPECT_EQ(rows[2][1], 1);
    EXPECT_EQ(rows[2][2], 0) << "the original took the building site away from the competitor";
}
// Many, few and no figures, one after the other in the same window.
TEST_F(ViewCompare, Figures) {
    start(kSaves[0]);
    same("figures", [] {
        const guest::addr w = guest::call(port::window_functions()[size_t(Window::BranchInformation)].builder, {words("")}), table = guest::alloc(256);
        auto& window = guest::ref<gui::Window>(w);
        std::vector<uint32_t> fields;
        for (int32_t i = 0; i < window.count; ++i) if (window.in_order[i].element->kind == gui::Kind::Picture && window.in_order[i].element->area.right - window.in_order[i].element->area.left > 60) fields.push_back(uint32_t(window.in_order[i].id));
        record(uint32_t(fields.size()));
        fields.resize(std::min(fields.size(), size_t(4)));
        std::mt19937 random(3);
        for (const uint32_t field : fields) for (const uint32_t most : {3u, 1u, 0u, 2u, 14u, 2u}) for (const guest::addr f : {0x48a5a0u, 0x48a970u, 0x48ac00u, 0x48aef0u, 0x48b1b0u}) {
            for (uint32_t i = 0; i < 64; ++i) guest::ref<uint32_t>(table + 4 * i) = random() % (most + 1) * (random() % 3 == 0 || f == 0x48aef0 || f == 0x48b1b0);
            if (f == 0x48a970) for (const uint32_t r : {8u, 9u, 12u, 21u, 25u, 26u, 27u, 28u, 35u}) guest::ref<uint32_t>(table + 4 * r) = 0; // without a picture
            if (f == 0x48a5a0) record(method(f, w, field, random() % 6, table));
            else record(method(f, w, field, table));
            Hash h;
            for (int32_t i = 0; i < window.count; ++i) {
                const gui::Element& e = *window.in_order[i].element;
                h.add(uint32_t(window.in_order[i].id)); h.add(uint32_t(e.x)); h.add(uint32_t(e.y));
                if (e.hint) h.add_bytes(e.hint.get(), std::strlen(e.hint.get()));
            }
            record(h.value());
        }
    });
}
TEST_F(ViewCompare, MoreQuestions) {
    start(kSaves[0]);
    same("more questions", [] {
        sim::Game& g = sim::game();
        const guest::addr out = words(""), table = guest::alloc(256);
        const auto result = [](guest::addr f, std::initializer_list<uint32_t> a) { uint64_t v; const double d = float_call(f, to_guest(&sim::game()), a); std::memcpy(&v, &d, 8); record(uint32_t(v)); record(uint32_t(v >> 32)); };
        for (int32_t c = -1; c <= sim::kCompanies; ++c) for (int32_t i = 0; i < 4; ++i) record(method(0x489850, c, i));
        const sim::List& rivals = guest::ref<sim::List>(method(0x489880));
        for (int32_t i = 0; i < rivals.count; ++i) record(to_guest(rivals.at<void>(i)));
        for (int32_t i = 0; i < g.cities().count; ++i) record(method(0x489950, to_guest(g.cities().at<sim::City>(i))));
        for (int32_t t = -1; t < g.furniture_types().count; ++t) for (int32_t variant = 0; variant < 2; ++variant) {
            sim::FurnitureType* const type = g.furniture_types().at<sim::FurnitureType>(t);
            if (type && *type->tiles(variant) != -1) {
                method(0x4897c0, t, variant, out, out + 4);
                record(guest::ref<uint32_t>(out));
                record(guest::ref<uint32_t>(out + 4));
                record(method(0x489b20, guest::ref<uint32_t>(out + 4), t, variant));
            }
            record(method(0x489b20, 5, t, variant));
        }
        for (int32_t i = 0; i < g.people().count; ++i) {
            sim::Person& p = *g.person(i);
            for (const guest::addr f : {0x48a2d0u, 0x48a3b0u}) if (p.role() >= sim::Role::JobSeeker || i % 20 == 0) record(method(f, to_guest(&p)));
            if (p.role() == sim::Role::Official) record(method(0x48b960, p.partner()));
        }
        record(method(0x48b960, 999));
        for (uint32_t kind = 0; kind < 12; ++kind) result(0x489070, {to_guest(&g.played_city()), kind});
        for (int32_t c = 0; c < sim::kCompanies; ++c) {
            record(method(0x48ca10, c));
            for (int32_t group = -1; group < 9; ++group) record(method(0x48c920, group, c));
            sim::Company* const company = g.company_or_none(c);
            for (int32_t i = 0; company && i < company->warehouses().count; ++i) {
                sim::Stock s{};
                for (const int32_t grams : {0, 1, 777, 150'000}) for (const int32_t delivered : {0, 1}) {
                    s.grams = grams;
                    s.delivered = delivered;
                    s.price = 1.37f;
                    guest::ref<sim::Stock>(table) = s;
                    result(0x48c060, {table, to_guest(company)});
                    record(guest::ref<uint32_t>(table));
                }
            }
            if (company) for (int32_t entry : {0, 1, -1}) {
                company->contest_entry() = entry;
                record(uint8_t(method(0x48e060)));
            }
        }
        const auto targets = [&] {
            guest::ref<int32_t>(out) = guest::ref<int32_t>(out + 4) = -1;
            record(method(0x48cc10, out, out + 4));
            record(guest::ref<uint32_t>(out));
            record(guest::ref<uint32_t>(out + 4));
            for (int32_t c = 0; c < sim::kCompanies; ++c) for (const int32_t place : {0, 1, 2, 20, 21, 40}) record(uint8_t(method(0x48cd40, place, c)));
        };
        targets();
        for (int32_t i = 0; i < g.people().count; ++i) { // criminals of the user in some buildings of a rival
            sim::Person& p = *g.person(i);
            if (p.role() != sim::Role::Gangster && p.role() != sim::Role::Thug) continue;
            p.hired_by() = g.own_company();
            p.assignment() = p.building() = g.company(1)->restaurants().at<sim::Restaurant>(0)->building();
            p.job() = sim::Job(0x19);
        }
        targets();
        for (uint32_t role = 0; role < 40; ++role) record(guest::call(0x48d110, {role}));
        for (uint32_t line = 0; line < 21; ++line) record(guest::call(0x482710, {line}));
        for (int32_t i = 0; i < g.people().count; i += 31) {   // once more, which gives him another number
            sim::Person& p = *g.person(i);
            if (p.inside() || !p.home()) continue;
            record(method(0x482790, to_guest(&p)));
            record(uint32_t(p.id()));
            record(uint32_t(p.state()));
        }
        for (int32_t i = 0; i < 60; i += 7) {
            method(0x48c040, i % 4, i);
            record(method(0x48c000, i));
            record(method(0x48c020, i, to_guest(g.played_city().buildings().at<sim::Building>(i))));
        }
    });
}
TEST_F(ViewCompare, ManyPeople) {
    start(kSaves[0]);
    // The original's functions for sorting have variables of their own.
    for (uint32_t turn = 0; turn < 6; ++turn) same(std::format("many people {}", turn), [turn] {
        sim::Game& g = sim::game();
        seed(turn * 77 + 5);
        const guest::addr table = guest::alloc(0x100);
        const sim::List& free = guest::ref<sim::List>(method(0x48c340));
        record(uint32_t(free.count));
        for (int32_t c = 0; c < sim::kCompanies; ++c) for (const int32_t group : {-1, 0, 3}) method(0x48c2c0, c, int32_t(turn) * 9 - 20, group);
        const sim::List& buildings = g.played_city().buildings();
        for (int32_t i = int32_t(turn); i < buildings.count; i += 13) {
            sim::Building& b = *buildings.at<sim::Building>(i);
            if (b.facing() == -1 || b.door() < 0) continue;     // nobody goes there
            record(method(0x48cdd0, to_guest(&b), table));
            for (uint32_t k = 0; k < 64; ++k) record(guest::ref<uint32_t>(table + k * 4));
            if (turn == 1 || turn > 2) method(0x48c6d0, to_guest(&b));
            if (turn == 0 || turn > 2) method(0x48b420, to_guest(&b));
            bool have_plans = true;                         // the original cannot do without
            for (int32_t k = 0; k < g.people().count; ++k) if (g.person(k)->building().get() == &b && (!g.person(k)->plan(g.three_hours()) || !g.person(k)->figure() || !g.person(k)->node())) have_plans = false;
            if (have_plans && turn > 1) method(0x48b500, to_guest(&b));
        }
        for (int32_t i = 0; i < g.people().count; ++i) {
            sim::Person& p = *g.person(i);
            const auto r = p.role();
            if (r < sim::Role::Policeman || (r > sim::Role::Policeman && r < sim::Role::Punk) || i % 6 != int32_t(turn)) continue;
            method(0x48c220, to_guest(p.whereabouts()), turn % 2, turn > 3 ? to_guest(&p) : 0);
            record(uint32_t(p.job()));
        }
        if (turn < 2) method(0x48c400, 15, -1, 0);
        else method(0x48c400, 15, turn % 4, turn % 2 ? 5 : -5);
        for (int32_t i = 0; i < g.people().count; ++i) record(uint32_t(g.person(i)->errand()));
    });
}
} // namespace pc2::live
