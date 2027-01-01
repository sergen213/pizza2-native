// The whole game without fastfood2.exe: the program is not in the installation, only what the installer kept of it.
#include "without_program.h"
#include <gtest/gtest.h>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <fstream>
#include <functional>
#include <mutex>
#include <unistd.h>
#include <utility>
#include <vector>
#include "game/save_format.h"
#include "installer/installer.h"
#include "sim/branch_views.h"
#include "sim/ad_campaign.h"
#include "sim/rival_mind_state.h"
#include "sim/rivals.h"
#include "sim/employee.h"
#include "sim/host.h"
#include "sim/company.h"
#include "sim/car.h"
#include "sim/city.h"
#include "sim/clock.h"
#include "sim/game.h"
#include "sim/game_start.h"
#include "sim/game_windows.h"
#include "sim/gui_menu.h"
#include "sim/gui_window.h"
#include "sim/lock.h"
#include "sim/person.h"
#include "sim/building.h"
#include "sim/recipe.h"
#include "sim/score.h"
#include "sim/duties.h"
#include "sim/map.h"
#include "sim/map_view.h"
#include "sim/object_windows.h"
#include "sim/menu_windows.h"
#include "sim/placing.h"
#include "sim/portraits.h"
#include "sim/sprite.h"
#include "sim/program.h"
#include "sim/restaurant.h"
#include "sim/texts.h"
#include "sim/view_pages_town.h"
#include "sim/view_town_ports.h"
#include "sim/sound.h"
#include "sim/window_ports.h"
#include "sim/people_internal.h"
#include "sim/visits.h"
#include "sim/window_events.h"

using namespace pc2;
using namespace pc2::live;
namespace fs = std::filesystem;
namespace {
sim::Map& town() { return *running_game()->played_city().map(); }
void change_view(int32_t view) { guest::thiscall(0x4850a0, sim::address_of(running_game()), {uint32_t(view), 0}); }
bool shows(int32_t view) {
    return User::wait([&] { sim::Game* const g = running_game(); return g->view() == view && !g->next_view(); }, 500);
}
} // namespace

// Found by long_play: the view was beside the map afterwards, and the picture of the town crashed.
TEST_F(WithoutProgram, LeavingTheTownBeforeItsNewHeightIsShown) {
    constexpr int32_t kFar = 2, kNear = 0;
    MainThread::install();
    for (const int32_t other : {sim::Game::PizzaView, sim::Game::RestaurantView, sim::Game::StatisticsView}) {
        if (other == sim::Game::RestaurantView && !MainThread::get([] { return running_game()->company(1)->restaurants().count; })) continue;
        SCOPED_TRACE(other);
        MainThread::run([] { guest::thiscall(0x485a80, sim::address_of(running_game()), {uint32_t(kNear)}); });
        game::set_redraw_period(16);
        game->pause(1000);                                      // some pictures
        game::set_redraw_period(1000);                          // so none comes between the two
        game->pause(100);
        MainThread::run([&] {
            sim::Game& g = *running_game();
            constexpr uint32_t kCorner = 100'000;
            guest::thiscall(0x48b8a0, sim::address_of(&g), {sim::address_of(&town()), kCorner, kCorner});
            guest::thiscall(0x485a80, sim::address_of(&g), {uint32_t(kFar)});
            if (other == sim::Game::RestaurantView) g.shown_restaurant() = g.company(1)->restaurants().at<Restaurant>(0);
            change_view(other);
        });
        ASSERT_TRUE(shows(other));
        MainThread::run([] { change_view(sim::Game::CityView); });
        ASSERT_TRUE(shows(sim::Game::CityView));
        game->pause(1500);
        ASSERT_FALSE(guest::has_exited());
        MainThread::run([] {
            sim::Map& m = town();
            EXPECT_LE(m.view_x(), m.view_max_x());
            EXPECT_LE(m.view_y(), m.view_max_y() + m.view_margin_bottom());
        });
    }
    quit();
}
// Found by long_play: a picture of the room from the height of the town crashed.
TEST_F(WithoutProgram, EnteringRestaurantsFromAbove) {
    const char* const saves = std::getenv("PC2_SAVE_DIR");
    if (!saves) GTEST_SKIP() << "PC2_SAVE_DIR is not set";
    ASSERT_NO_FATAL_FAILURE(load(fs::path(saves) / "third-quarter.piz"));
    constexpr uint32_t kFar = 2;
    MainThread::install();
    game::set_redraw_period(1);                                 // so that one comes in the worst moment
    User user(1);
    for (int i = 0; i < 100 && !guest::has_exited(); ++i) {
        MainThread::run([] { guest::thiscall(0x485a80, sim::address_of(running_game()), {kFar}); });
        game->pause(30);
        const auto [company, restaurant] = MainThread::get([&] {
            std::vector<std::pair<int32_t, int32_t>> all;
            for (int32_t c = 0; c < sim::kCompanies; ++c) if (Company* const owner = running_game()->company(c).get()) for (int32_t r = 0; r < owner->restaurants().count; ++r) all.emplace_back(c, r);
            return all[size_t(i) % std::min(all.size(), size_t(3))];
        });
        ASSERT_TRUE(user.enter(company, restaurant));
        MainThread::run([] {                                    // the user looks into the last corner, where the view is also next time
            constexpr uint32_t kCorner = 100'000;
            guest::thiscall(0x48b8a0, sim::address_of(running_game()), {sim::address_of(running_game()->shown_map().get()), kCorner, kCorner});
        });
        game->pause(20);
        ASSERT_TRUE(user.go(sim::Game::CityView));
    }
    ASSERT_FALSE(guest::has_exited());
    quit();
}
// Found by long_play: the page about him was filled with the plan of a restaurant that the user does not have.
TEST_F(WithoutProgram, DismissingSomebodyAfterAVisitToARival) {
    const char* const saves = std::getenv("PC2_SAVE_DIR");
    if (!saves) GTEST_SKIP() << "PC2_SAVE_DIR is not set";
    ASSERT_NO_FATAL_FAILURE(load(fs::path(saves) / "third-quarter.piz"));
    MainThread::install();
    User user(1);
    enum { kDismiss = 1151 };
    Restaurant* const own = MainThread::get([] { return running_game()->company(0)->restaurants().at<Restaurant>(0); });
    const auto workers = [&] { return MainThread::get([&] { return own->staff().count; }); };
    const int before = workers();
    ASSERT_GT(before, 0);
    MainThread::run([&] {
        sim::Game& g = *running_game();
        Restaurant* const rival = g.company(1)->restaurants().at<Restaurant>(0);
        ASSERT_TRUE(rival);
        while (g.company(0)->restaurants().find(rival->number())) ++rival->number();     // one that the user has no restaurant for
        g.shown_restaurant() = rival;
        Person& p = *own->staff().at<sim::Shift>(0)->employee->person();
        g.shown_person() = nullptr;
        guest::thiscall(0x483fd0, sim::address_of(&g), {0, sim::address_of(&p), 0, 1});  // a click on him in the street
    });
    ASSERT_TRUE(user.press_in_page(kDismiss));
    user.answer(true);
    ASSERT_FALSE(guest::has_exited());
    EXPECT_EQ(workers(), before - 1);
    quit();
}
// Found by long_play: crashed when an hour passed after a click on the small map, which lets go of the employee, while his page stays open.
TEST_F(WithoutProgram, AnHourPassesOnThePageOfAnEmployeeWhoIsNotChosenAnyMore) {
    const char* const saves = std::getenv("PC2_SAVE_DIR");
    if (!saves) GTEST_SKIP() << "PC2_SAVE_DIR is not set";
    ASSERT_NO_FATAL_FAILURE(load(fs::path(saves) / "third-quarter.piz"));
    MainThread::install();
    enum { kDismiss = 1151 };
    MainThread::run([] {
        sim::Game& g = *running_game();
        Person& p = *g.company(0)->restaurants().at<Restaurant>(0)->staff().at<sim::Shift>(0)->employee->person();
        guest::thiscall(0x483fd0, sim::address_of(&g), {0, sim::address_of(&p), 0, 1});  // a click on him in the street
    });
    User user(1);
    ASSERT_TRUE(user.wait([] { return running_game()->page() && running_game()->page()->find(kDismiss); }, 200));
    MainThread::run([] {
        sim::Game& g = *running_game();
        g.shown_person() = nullptr;                             // as press_map() does it
        g.person_was_chosen() = 1;
        g.page()->notify(sim::kHourHasPassed, gui::Note::Answer);
    });
    game->pause(500);
    ASSERT_FALSE(guest::has_exited());
    EXPECT_TRUE(MainThread::get([] { return running_game()->page() && running_game()->page()->find(kDismiss); }));   // the page is still there
    quit();
}
// Found by long_play: a click on somebody who took part in an older contest, or who has just left this one, crashed.
TEST_F(WithoutProgram, EntrantsOfAnOlderContest) {
    enum { kTaskTab = 1027, kFirstEntrant = 8001, kSecondEntrant = 1026 };
    MainThread::install();
    User user(1);
    const auto take_part = [](int32_t companies) {
        MainThread::run([=] {
            sim::Game& g = *running_game();
            g.played_city().contest_hours() = 24;
            for (int32_t i = 0; i < sim::kCompanies; ++i) if (Company* const c = g.company(i).get()) {
                c->contest_entry() = i < companies ? 0 : -1;
                if (c->contest_recipe()) continue;
                const guest::addr recipe = guest::call(0x54e221, {sim::Recipe::kBytes});
                guest::thiscall(0x50fc20, recipe, {0, 0});
                c->contest_recipe() = guest::ptr<sim::Recipe>(recipe);
            }
        });
    };
    const auto open_task = [&] { return user.go(sim::Game::CityView) && user.go(sim::Game::PizzaView) && user.open_tab(kTaskTab); };
    take_part(2);
    MainThread::run([] { sim::branch_views().contest.company = sim::kCompanies - 1; }); // as in the mission before; it is not in this game
    ASSERT_TRUE(open_task());
    EXPECT_TRUE(user.press_in_page(kSecondEntrant));
    EXPECT_TRUE(user.press_in_page(kFirstEntrant));             // the button that is down cannot be pressed again
    take_part(1);                                               // he leaves while the page is open
    EXPECT_TRUE(user.press_in_page(kSecondEntrant));
    ASSERT_FALSE(guest::has_exited());
    MainThread::run([] {                                        // a company that was looked at last, and is in the game, but not in this contest
        sim::branch_views().contest.company = 1;
        running_game()->company(1)->contest_recipe() = nullptr;
    });
    ASSERT_TRUE(open_task());                                   // and is not there any more when it is opened again
    EXPECT_FALSE(user.press_in_page(kSecondEntrant));
    ASSERT_FALSE(guest::has_exited());
    quit();
}
TEST_F(WithoutProgram, SavingOverARenamedGameNeverReplacesSlotZero) {
    ASSERT_NO_FATAL_FAILURE(save());
    const fs::path folder = quick_file().parent_path();
    for (const char* name : {"save_000.piz", "save_backup.piz", "SAVE_1000.PIZ"}) fs::copy_file(quick_file(), folder / name);
    MainThread::install();
    User user(1);
    ASSERT_TRUE(user.go(sim::Game::SystemView));
    ASSERT_TRUE(user.open_tab(1012)); // saved games
    ASSERT_TRUE(User::wait([] { return sim::town_view_state().save.games.get() != nullptr; }, 200));
    const auto replace = [](const char* path) {
        return MainThread::get([&] {
            auto& list = sim::town_view_state().save;
            for (int32_t i = 0; i < list.games->live; ++i) {
                const auto& entry = *list.games->at<sim::ListEntry>(i);
                if (!entry.third || std::strcmp(entry.third.get(), path) != 0) continue;
                list.chosen = i;
                sim::on_save_game_event(*running_game()->page(), sim::kSaveGame, gui::Note::Answer, guest::strdup("Replacement"));
                return true;
            }
            return false;
        });
    };
    ASSERT_TRUE(replace("save\\games\\SAVE_1000.PIZ"));
    ASSERT_TRUE(replace("save\\games\\save_backup.piz"));
    EXPECT_EQ(MainThread::get([] { return sim::town_view_state().last_save; }), 1000);
    for (const char* name : {"save_000.piz", "save_backup.piz", "SAVE_1000.PIZ"}) {
        sim::SaveHead head;
        ASSERT_TRUE(std::ifstream(folder / name, std::ios::binary).read(reinterpret_cast<char*>(&head), sizeof head));
        EXPECT_STREQ(head.title, std::strcmp(name, "SAVE_1000.PIZ") == 0 ? "Replacement" : "Quicksave") << name;
    }
    quit();
}

TEST_F(WithoutProgram, MenuChecksUppercaseSavesAndRestoresRivalMemory) {
    {
        const std::lock_guard lock(sim::mind_lock());
        auto& memory = sim::mind_memory(1);
        memory.waits_until = 7;
        memory.rooms[1] = {.style = 2, .grade = 1};
    }
    ASSERT_NO_FATAL_FAILURE(save());
    const fs::path file = quick_file().parent_path() / "SAVE_001.PIZ";
    fs::rename(quick_file(), file);
    fs::rename(quick_file().string() + ".minds", file.string() + ".minds");
    MainThread::install();
    MainThread::run([] {
        next_menu_page() = sim::MenuPage::Main;
        running_game()->goes_on() = 0;
    });
    ASSERT_TRUE(game->wait([] { return !game->object() && game->menu_ready(); }, 10'000));
    const auto waits_until = [] {
        const std::lock_guard lock(sim::mind_lock());
        return sim::mind_memory(1).waits_until;
    };
    ASSERT_EQ(waits_until(), 0);

    // An interrupted save still has a header and appears in the menu. Reject it before starting the game.
    sim::SaveHead head{};
    head.magic = sim::SaveHead::kMagic;
    std::ofstream(file.parent_path() / "save_002.PiZ", std::ios::binary).write(reinterpret_cast<const char*>(&head), sizeof head);
    MainThread::run([] {
        std::strcpy(settings_of_game().saved_game, "save\\games\\save_002.PiZ");
        next_menu_page() = sim::MenuPage::PlaySavedGame;
    });
    ASSERT_TRUE(game->wait([] { return menus().box_is_open && menus().modal; }, 5000));
    EXPECT_EQ(game->object(), 0u);
    game->key("Escape");
    ASSERT_TRUE(game->wait(game->menu_ready, 5000));
    EXPECT_EQ(settings_of_game().saved_game[0], '\0');
    MainThread::run([] {
        std::strcpy(settings_of_game().saved_game, "save\\games\\SAVE_001.PIZ");
        next_menu_page() = sim::MenuPage::PlaySavedGame;
    });
    ASSERT_TRUE(game->wait(game->running, 10'000));
    EXPECT_EQ(waits_until(), 7);
    quit();
}

// The game ended here, because the function of the system was only in the tests.
TEST_F(WithoutProgram, DeletesASavedGame) {
    ASSERT_NO_FATAL_FAILURE(save());
    MainThread::install();
    const auto deletes = [](const char* name) {
        return MainThread::get([=] {
            constexpr uint32_t kDeleteFile = 0x54f613;
            const guest::addr text = guest::alloc(64, false);
            std::strcpy(guest::ptr<char>(text), name);
            return guest::call(kDeleteFile, {text}) == 0;
        });
    };
    EXPECT_TRUE(deletes("save\\games\\save_999.piz"));
    ASSERT_FALSE(guest::has_exited()) << guest::missing_function();
    EXPECT_FALSE(fs::exists(quick_file()));
    EXPECT_FALSE(deletes("save\\games\\save_999.piz"));
    quit();
}
// Found by long_play: a tab of the own restaurant was clicked, and a rival's one opened before the click was dealt with. The other way round as well.
TEST_F(WithoutProgram, AClickOnTheTabsOfTheRestaurantBefore) {
    const char* const saves = std::getenv("PC2_SAVE_DIR");
    if (!saves) GTEST_SKIP() << "PC2_SAVE_DIR is not set";
    ASSERT_NO_FATAL_FAILURE(load(fs::path(saves) / "third-quarter.piz"));
    MainThread::install();
    User user(1);
    constexpr int32_t kFurnishingOfBoth = 1014;
    for (const int32_t company : {1, 0}) {
        ASSERT_TRUE(user.enter(company, 0));
        MainThread::run([&] {
            gui::Window& other = *running_game()->page();       // any window that is not the bar with the tabs, as the one before is not any more
            if (company) sim::on_restaurant_tabs_event(other, kFurnishingOfBoth, gui::Note::Button, 1);
            else sim::on_rival_tabs_event(other, kFurnishingOfBoth, gui::Note::Button, 1);
        });
        game->pause(300);
        ASSERT_FALSE(guest::has_exited()) << company;
        EXPECT_EQ(MainThread::get([] { return running_game()->page_number(sim::Game::RestaurantView); }), 1);
    }
    quit();
}
// Found by long_play: a hired courier who is arrested was put in jail while he was on his way there, and then walked off the map.
TEST_F(WithoutProgram, WhoIsPutInJailStaysThere) {
    MainThread::install();
    sim::Figure* figure = nullptr;
    MainThread::run([&] {
        sim::Game& g = *running_game();
        sim::City& city = g.played_city();
        sim::Building* const police = city.random_building(sim::BuildingType::Residence, nullptr, false);
        ASSERT_TRUE(police && city.random_building(sim::BuildingType::Jail, nullptr, false));
        police->type() = sim::BuildingType::Police;
        Person& p = *city.add_people(1, sim::Role::Courier, 0);
        p.home() = police;
        p.appear_at(*police, false);
        p.hired_by() = g.own_company();
        p.condition() = sim::Condition::Arrested;
        sim::do_errand(p, sim::Errand::GoHome);
        figure = p.figure().get();
        ASSERT_TRUE(figure);
        EXPECT_EQ(p.home()->type(), sim::BuildingType::Jail);
        EXPECT_EQ(figure->path_position(), sim::Figure::kNoPath);
        g.played_city().map()->move_figures();
        EXPECT_FALSE(figure->moves());
    });
    quit();
}
// Games that were saved while somebody was already lost. Everybody comes back to the map, and goes on with his day in the hours after it.
TEST_F(WithoutProgram, WhoIsLostInASavedGameFindsBack) {
    const char* const saves = std::getenv("PC2_SAVE_DIR");
    if (!saves) GTEST_SKIP() << "PC2_SAVE_DIR is not set";
    ASSERT_NO_FATAL_FAILURE(load(fs::path(saves) / "third-quarter.piz"));
    MainThread::install();
    const auto lost = [](sim::Figure& f, sim::Map& m) { return m.is_lost(f); };
    const auto count_lost = [&] {
        return MainThread::get([&] {
            sim::Game& g = *running_game();
            int n = 0;
            for (int32_t i = 0; i < g.people().count; ++i) if (Person* const p = g.people().at<Person>(i); p && p->figure() && p->map()) n += lost(*p->figure(), *p->map());
            for (int32_t i = 0; i < g.cars().count; ++i) n += lost(*g.cars().at<sim::Car>(i)->figure(), *g.cars().at<sim::Car>(i)->map());
            return n;
        });
    };
    EXPECT_EQ(count_lost(), 0);                                 // nobody who is only somewhere in his day is taken for lost
    std::vector<int32_t> people;
    MainThread::run([&] {
        sim::Game& g = *running_game();
        const sim::Locked lock(g.figures_lock());
        g.pause();
        const auto lose = [&](sim::Figure& f, size_t how) {
            if (how % 3 != 2) f.path_position() = sim::Figure::kNoPath;                 // walks on without a way
            if (how % 3) f.animations()->set_position(f.animation(), -3000, 9000);      // is off the map
            f.sequence() = f.first_sequence();
            f.go_on();
        };
        for (int32_t i = 0; i < g.people().count && people.size() < 60; ++i)
            if (Person* const p = g.people().at<Person>(i); p && p->is_guest() && p->has_plan() && p->figure() && !p->inside() && !p->hidden() && p->is_walking()) {
                lose(*p->figure(), people.size());
                people.push_back(p->id());
            }
        for (int32_t i = 0; i < 6; ++i) lose(*g.cars().at<sim::Car>(i)->figure(), size_t(i));
    });
    ASSERT_GT(people.size(), 5u);
    const int before = count_lost();
    EXPECT_GE(before, int(people.size()));
    ASSERT_NO_FATAL_FAILURE(save());
    const fs::path kept = dir / "lost.piz";
    fs::copy_file(quick_file(), kept);
    ASSERT_NO_FATAL_FAILURE(load(kept));
    EXPECT_EQ(count_lost(), 0);
    // Within four hours each of them has a new way, or has arrived somewhere.
    std::vector<bool> goes_on(people.size()), drives(6);
    for (int quarter = 0; quarter < 16; ++quarter) {
        play(3);
        MainThread::run([&] {
            sim::Game& g = *running_game();
            for (size_t i = 0; i < people.size(); ++i) {
                Person* const p = g.person(people[i]);
                if (!p || p->inside() || p->hidden() || (p->figure() && p->is_walking())) goes_on[i] = true;
            }
            for (int32_t i = 0; i < 6; ++i) if (g.cars().at<sim::Car>(i)->figure()->path_position() != sim::Figure::kNoPath) drives[size_t(i)] = true;
        });
    }
    EXPECT_EQ(std::ranges::count(goes_on, true), std::ssize(goes_on));
    EXPECT_EQ(std::ranges::count(drives, true), std::ssize(drives));
    EXPECT_EQ(count_lost(), 0);
    std::printf("%zu people, %d lost with the cars\n", people.size(), before);
    quit();
}
// Found by long_play: a restaurant was closed while its page was open, and a mission ended while the user was in a restaurant.
TEST_F(WithoutProgram, ARestaurantThatIsGoneWhileItIsShown) {
    const char* const saves = std::getenv("PC2_SAVE_DIR");
    if (!saves) GTEST_SKIP() << "PC2_SAVE_DIR is not set";
    ASSERT_NO_FATAL_FAILURE(load(fs::path(saves) / "third-quarter.piz"));
    MainThread::install();
    User user(1);
    enum { kVisitItsWarehouse = 8003 };
    sim::Building* const b = MainThread::get([] { return running_game()->company(0)->restaurants().at<Restaurant>(0)->building().get(); });
    ASSERT_TRUE(user.look_at(*b));
    MainThread::run([&] {
        const int32_t owner = std::exchange(b->company(), -1);
        sim::on_branch_event(*running_game()->page(), kVisitItsWarehouse, gui::Note::Button, 1);
        sim::on_branch_event(*running_game()->page(), sim::kChooseBranch, gui::Note::Answer, 0);
        b->company() = owner;
    });
    ASSERT_FALSE(guest::has_exited());
    ASSERT_TRUE(user.enter(0, 0));
    MainThread::run([&] {
        sim::Game& g = *running_game();
        g.shown_restaurant() = nullptr;
        sim::window_ports().sound().adapt_ambience(nullptr);
    });
    EXPECT_FALSE(guest::has_exited());
    quit();
}
// Read in the code while other people who wait for somebody were looked at: the kidnapper was shot, or his gang is gone, before the employee leaves.
TEST_F(WithoutProgram, WhoIsAbductedIsFreeWhenNobodyWaitsForHim) {
    const char* const saves = std::getenv("PC2_SAVE_DIR");
    if (!saves) GTEST_SKIP() << "PC2_SAVE_DIR is not set";
    ASSERT_NO_FATAL_FAILURE(load(fs::path(saves) / "day-one-noon.piz"));
    MainThread::install();
    enum Kidnapper { Deleted, Dismissed, WithoutHeadquarters, Waiting, Kinds };
    std::vector<int32_t> victims;
    MainThread::run([&] {
        sim::Game& g = *running_game();
        const sim::Locked lock(g.figures_lock());
        Company& gang = *g.company(1);
        sim::Building* const den = gang.headquarters() ? gang.headquarters().get() : g.played_city().random_building(sim::BuildingType::Residence, nullptr, false);
        for (int32_t c = 0; c < sim::kCompanies; ++c) {
            Company* const company = g.company(c).get();
            for (int32_t n = 0; company && n < company->restaurants().count; ++n) {
                Restaurant& r = *company->restaurants().at<Restaurant>(n);
                for (int32_t i = 0; i < r.staff().count && victims.size() < Kinds; ++i) {
                    Person& v = *r.staff().at<sim::Shift>(i)->employee->person();
                    if (!v.inside() || !v.figure()) continue;
                    const auto kind = Kidnapper(victims.size());
                    Person& kidnapper = *g.played_city().add_people(1, sim::Role::Gangster, 0);
                    kidnapper.hired_by() = kind == Dismissed ? -1 : 1;
                    v.set_state(sim::State::Abducted);          // as abduct() does it
                    v.condition() = sim::Condition::Abducted;
                    g.rivals()->replace_victim(r, v);
                    v.partner() = kind == Deleted ? 1'000'000 : kidnapper.id();
                    gang.headquarters() = kind == WithoutHeadquarters ? nullptr : den;
                    v.leave_restaurant();
                    victims.push_back(v.id());
                    EXPECT_EQ(v.condition(), kind == Waiting ? sim::Condition::Abducted : sim::Condition::None) << kind;
                    EXPECT_EQ(g.staff().at<sim::Employee>(v.employee())->company() == -1, kind != Waiting) << kind;
                    i = -1;                                     // he is not in the list any more
                }
            }
        }
        gang.headquarters() = den;
    });
    ASSERT_EQ(victims.size(), size_t(Kinds)) << "not enough employees at work";
    play(36);                                                   // three hours
    ASSERT_FALSE(guest::has_exited());
    MainThread::run([&] {
        sim::Game& g = *running_game();
        for (int32_t kind = 0; kind < Waiting; ++kind) {
            Person* const p = g.person(victims[size_t(kind)]);
            if (!p) continue;                                   // hired as somebody else, or he left the city
            EXPECT_TRUE(p->hidden() || p->inside() || (p->figure() && !p->map()->is_lost(*p->figure()))) << kind;
            EXPECT_NE(p->condition(), sim::Condition::Abducted) << kind;
        }
    });
    quit();
}
// Found by long_play: a poster for a restaurant that was given up while the page about it was open.
TEST_F(WithoutProgram, ACampaignForARestaurantThatIsGoneEnds) {
    const char* const saves = std::getenv("PC2_SAVE_DIR");
    if (!saves) GTEST_SKIP() << "PC2_SAVE_DIR is not set";
    ASSERT_NO_FATAL_FAILURE(load(fs::path(saves) / "third-quarter.piz"));
    MainThread::install();
    MainThread::run([&] {
        sim::Game& g = *running_game();
        Company& own = *g.company(0);
        sim::Building* wall = nullptr;                          // a place for a poster
        sim::List& all = g.played_city().buildings();
        for (int32_t i = 0; i < all.count && !wall; ++i) if (auto* const b = all.at<sim::Building>(i); b && b->influence() && b->company() == -1) wall = b;
        ASSERT_TRUE(wall);
        const int32_t before = own.campaigns().count;
        for (const auto kind : {sim::AdCampaign::Kind::Poster, sim::AdCampaign::Kind::Restaurant}) {
            auto* const a = static_cast<sim::AdCampaign*>(sim::host().allocate(sim::AdCampaign::kBytes));
            a->create();
            a->set_kind(kind);
            a->place() = wall->place();
            a->restaurant() = 9999;
            a->start(true, own.number());
            own.campaigns().add(a);
        }
        own.advertise(10);
        EXPECT_EQ(own.campaigns().count, before);
        own.advertise(11);
    });
    EXPECT_FALSE(guest::has_exited());
    quit();
}
// The original never gives back a served pizza, litter that was swept up, and boxes that are empty. They stay for ten seconds, because another thread may see
// them. use_up: takes something out of a restaurant, and returns where it was.
class UsedUp : public WithoutProgram {
protected:
    void expect_given_back(const char* save, const std::function<std::vector<const void*>(sim::Game&)>& use_up) {
        const char* const saves = std::getenv("PC2_SAVE_DIR");
        if (!saves) GTEST_SKIP() << "PC2_SAVE_DIR is not set";
        ASSERT_NO_FATAL_FAILURE(load(fs::path(saves) / save));
        MainThread::install();
        std::vector<const void*> used;
        MainThread::run([&] {
            sim::Game& g = *running_game();
            g.pause();
            const sim::Locked lock(g.figures_lock());
            used = use_up(g);
        });
        for (const void* const p : used) {
            ASSERT_TRUE(p);
            EXPECT_NE(guest::alloc_size(guest::to_guest(p)), size_t(-1));       // not at once
        }
        game->pause(10'500);
        MainThread::run([] { sim::host().release_later(sim::host().allocate(16)); });
        for (const void* const p : used) EXPECT_EQ(guest::alloc_size(guest::to_guest(p)), size_t(-1));
        quit();
    }
    static void each_restaurant(sim::Game& g, const std::function<void(Restaurant&)>& f) {
        for (int32_t c = 0; c < sim::kCompanies; ++c) if (Company* const company = g.company(c).get())
            for (int32_t n = 0; n < company->restaurants().count; ++n) f(*company->restaurants().at<Restaurant>(n));
    }
};
TEST_F(UsedUp, PizzasAndLitter) {
    expect_given_back("day-one-noon.piz", [](sim::Game& g) {
        Restaurant& r = *g.company(0)->restaurants().at<Restaurant>(0);
        Person& guest = *g.played_city().add_people(1, sim::Role::Teen, 0);
        auto* const order = static_cast<sim::Order*>(sim::host().allocate(sizeof(sim::Order)));
        order->guest = guest.id();
        r.add_served(order);
        r.remove_served(guest);
        sim::Furniture* litter = nullptr;
        each_restaurant(g, [&](Restaurant& place) {
            const int32_t before = place.litter().count;
            for (int32_t i = 0; i < 24; ++i) place.open_hours()[i] = 1;
            if (!litter) place.drop_litter();
            if (!litter && place.litter().count > before) place.remove_litter(litter = place.litter().at<sim::Furniture>(before));
        });
        return std::vector<const void*>{order, litter};
    });
}
TEST_F(UsedUp, Boxes) {
    expect_given_back("day-one-noon.piz", [](sim::Game& g) {
        Restaurant& r = *g.company(0)->restaurants().at<Restaurant>(0);
        if (!r.stocks().count) r.create_stocks();
        const int id = r.choose_empty_stock();
        sim::Stock& stock = *r.stock(id);
        stock.grams = sim::Stock::kFull;                        // an empty one is cleared away at once
        r.deliver(id);
        const void* const box = r.furniture_at(stock.column, stock.row);
        r.clear_stock(stock);
        return std::vector{box};
    });
}
// Found by long_play: a town had lost its only building of a kind, and somebody came who lives in one.
TEST_F(WithoutProgram, ATownWithoutAJail) {
    MainThread::install();
    MainThread::run([] {
        sim::Game& g = *running_game();
        sim::City& city = g.played_city();
        while (sim::Building* const jail = city.random_building(sim::BuildingType::Jail, nullptr, false)) jail->type() = sim::BuildingType::Ruin;
        for (const auto role : {sim::Role::Thug, sim::Role::Gangster, sim::Role::Courier, sim::Role::Guard, sim::Role::Punk}) {
            Person& p = *city.add_people(1, role, 0);
            ASSERT_TRUE(p.home()) << int(role);
            p.follow_plan();
            p.hired_by() = g.own_company();
            g.company(g.own_company())->dismiss(p.id());
            ASSERT_TRUE(p.home()) << int(role);
        }
    });
    play(12);
    EXPECT_FALSE(guest::has_exited());
    quit();
}
// A criminal who was dismissed is still in the street.
TEST_F(WithoutProgram, ACriminalWhoWorksForNobody) {
    MainThread::install();
    MainThread::run([] {
        sim::Game& g = *running_game();
        for (const auto role : {sim::Role::Thug, sim::Role::Gangster, sim::Role::Courier, sim::Role::Punk}) {
            Person& p = *g.played_city().add_people(1, role, 0);
            ASSERT_EQ(p.hired_by(), -1);
            g.shown_person() = &p;
            ASSERT_TRUE(sim::open_subject(g, sim::Subject::Criminal)) << int(role);
        }
    });
    ASSERT_FALSE(guest::has_exited());
    quit();
}
// Found by long_play: the restaurant was given up between the click on it and the change of the view.
TEST_F(WithoutProgram, ARestaurantIsGoneBeforeItIsEntered) {
    MainThread::install();
    User user(1);
    ASSERT_TRUE(user.go(sim::Game::StatisticsView));
    MainThread::run([] {
        sim::Game& g = *running_game();
        g.shown_restaurant() = nullptr;
        guest::thiscall(0x4850a0, sim::address_of(&g), {uint32_t(sim::Game::RestaurantView), 0});
    });
    EXPECT_TRUE(user.wait([] { return running_game()->view() == sim::Game::CityView && !running_game()->next_view(); }, 200));
    EXPECT_FALSE(guest::has_exited());
    quit();
}
// Found by long_play: a click on a portrait of the staff statistics after the restaurant was given up.
TEST_F(WithoutProgram, StaffStatisticsOfARestaurantThatIsGone) {
    const char* const saves = std::getenv("PC2_SAVE_DIR");
    if (!saves) GTEST_SKIP() << "PC2_SAVE_DIR is not set";
    ASSERT_NO_FATAL_FAILURE(load(fs::path(saves) / "third-quarter.piz"));
    MainThread::install();
    User user(1);
    constexpr int32_t kStaffPage = 2, kThirdPortrait = 8022;
    MainThread::run([] { running_game()->page_number(sim::Game::StatisticsView) = kStaffPage; });
    ASSERT_TRUE(user.go(sim::Game::StatisticsView));
    ASSERT_TRUE(MainThread::get([] { return running_game()->page()->find(kThirdPortrait) != nullptr; }));
    MainThread::run([] {
        sim::town_view_state().staff.restaurant = 9999;
        running_game()->page()->notify(kThirdPortrait, gui::Note::Static);
        for (const int32_t answer : {sim::kSkillCourse, sim::kTreatment}) running_game()->page()->notify(answer, gui::Note::Answer);
    });
    game->pause(300);
    EXPECT_FALSE(guest::has_exited());
    quit();
}
// The original shows an empty frame.
TEST_F(WithoutProgram, GuardsHaveFacesWhereTheyAreHired) {
    const char* const saves = std::getenv("PC2_SAVE_DIR");
    if (!saves) GTEST_SKIP() << "PC2_SAVE_DIR is not set";
    ASSERT_NO_FATAL_FAILURE(load(fs::path(saves) / "third-quarter.piz"));
    MainThread::install();
    MainThread::run([] {
        constexpr int32_t kHiringPage = 9, kCooks = 8100, kGuards = 8104, kNext = 1121, kFace = 8003;
        sim::Game& g = *running_game();
        g.played_city().headquarters_level()[g.own_player_company()] = 4;
        sim::let_guards_have_faces(true);
        const auto open = [&]() -> gui::Window& {
            g.next_view() = sim::Game::OfficeView;
            sim::change_to_next_view(g);
            sim::program().menu->deliver();
            sim::close_page(g);
            g.page_number(sim::Game::OfficeView) = kHiringPage;
            sim::program().menu->show(int32_t(sim::open_administration_page(g)));
            return *g.page();
        };
        const auto face = [](gui::Window& w) {
            sim::Sprite& s = *w.picture(kFace)->sprite;
            const auto* const px = reinterpret_cast<const uint8_t*>(s.pixels());
            return std::vector<uint8_t>(px, px + size_t(s.row_bytes()) * size_t(s.rows()));
        };
        const auto click = [](gui::Window& w, int32_t id) { sim::on_hire_staff_event(w, id, gui::Note::Button, 1); };
        std::vector<std::pair<int32_t, std::vector<uint8_t>>> seen;
        for (int round = 0; round < 2; ++round) {
            gui::Window& w = open();
            click(w, kCooks);
            const auto cook = face(w);
            click(w, kGuards);
            for (int i = 0; i < 5; ++i) {
                Person* const guard = sim::branch_views().hiring.guard.get();
                ASSERT_TRUE(guard);
                const auto now = face(w);
                EXPECT_NE(now, cook);
                EXPECT_NE(now, std::vector<uint8_t>(now.size(), now[0]));
                const auto known = std::ranges::find(seen, guard->id(), &std::pair<int32_t, std::vector<uint8_t>>::first);
                if (known == seen.end()) seen.emplace_back(guard->id(), now);
                else EXPECT_EQ(known->second, now) << "another face for the same guard";
                click(w, kNext);
            }
            click(w, kCooks);
            EXPECT_EQ(face(w), cook);
        }
        ASSERT_GT(seen.size(), 2u);
        EXPECT_NE(seen[0].second, seen[1].second);
        sim::let_guards_have_faces(false);
    });
    EXPECT_FALSE(guest::has_exited());
    quit();
}
TEST_F(WithoutProgram, ANewGameUntilTheNextDay) {
    constexpr int kStepsOfADay = 288;
    play(kStepsOfADay + 3);
    ASSERT_NO_FATAL_FAILURE(save());
    quit();
}
TEST_F(WithoutProgram, EverySavedGame) {
    const char* const saves = std::getenv("PC2_SAVE_DIR");
    if (!saves) GTEST_SKIP() << "PC2_SAVE_DIR is not set";
    std::vector<fs::path> files;
    for (const auto& e : fs::directory_iterator(saves)) if (e.path().extension() == ".piz") files.push_back(e.path());
    std::ranges::sort(files);
    ASSERT_FALSE(files.empty());
    for (const fs::path& file : files) {
        SCOPED_TRACE(file.filename().string());
        ASSERT_NO_FATAL_FAILURE(load(file));
        play(13);                                               // over the end of an hour
        ASSERT_NO_FATAL_FAILURE(save());
        ASSERT_FALSE(guest::has_exited()) << guest::missing_function();
    }
    quit();
}

// The clock can end an hour when the old game is already deleted and the new one not yet complete.
TEST_F(WithoutProgram, HoursThatEndDuringLoadingDoNotCount) {
    const char* const saves = std::getenv("PC2_SAVE_DIR");
    if (!saves) GTEST_SKIP() << "PC2_SAVE_DIR is not set";
    uint32_t hours[2];
    for (const bool end : {false, true}) {
        if (end) game->host.on_picture = [] {
            const sim::ProgramState& p = sim::program();
            if (p.menu->modal && p.menu->modal == p.loading_window) p.menu->tell_game(sim::gui::Note(sim::GameNote::HourPassed), 0);
        };
        ASSERT_NO_FATAL_FAILURE(load(fs::path(saves) / "one-restaurant.piz"));
        hours[end] = sim::game().clock().total_hours;
    }
    EXPECT_LE(hours[1] - hours[0], 1u);                         // the last one may come when everything is complete
    ASSERT_FALSE(guest::has_exited()) << guest::missing_function();
    quit();
}
// Where the original crashes, because two threads are at work or the mouse moves while a view is closed.
TEST_F(WithoutProgram, NothingWhereSomethingIsExpected) {
    static std::atomic<int> state{0};
    game->host.on_picture = [] {
        if (!guest::current_thread_id() || state.exchange(1)) return;
        sim::Game& g = sim::game();
        {
            const sim::Locked figures(g.figures_lock());
            const auto map = g.shown_map();
            const int32_t type = std::exchange(g.placed_type(), 0);
            g.shown_map() = nullptr;
            EXPECT_FALSE(sim::can_stand(g, {100, 100, false}, true));
            g.shown_map() = map;
            g.placed_type() = type;
        }
        int32_t column = -1, row = -1;
        sim::Map& m = *g.played_city().map();
        m.right_corner({200'000, 200'000, 200'100, 200'100}, column, row);      // of a view that lies beside the map
        EXPECT_TRUE(m.cell(column, row));
        {
            const sim::Locked figures(g.figures_lock());
            const auto restaurant = g.shown_restaurant();
            g.shown_restaurant() = nullptr;
            sim::fill_branch_staff(*g.main_window(), false, false);
            g.shown_restaurant() = restaurant;
        }
        constexpr uint32_t kNoFunction = 0x401001, kClosedWindow = 0x10;
        sim::program().menu->post(kNoFunction, kClosedWindow, 1, sim::gui::Note::Button, 0);
        state = 2;
    };
    ASSERT_TRUE(game->wait([] { return state == 2; }, 10'000));
    game->pause(500);
    ASSERT_FALSE(guest::has_exited()) << guest::missing_function();
    quit();
}

// The news that a window goes away can make its handler close it as well.
TEST_F(WithoutProgram, AWindowThatClosesItselfWhileItIsClosedIsDeletedOnce) {
    static std::atomic<int> state{0};
    static std::atomic<int> before, after;
    static const guest::addr handler = guest::make_thunk("test: handler", [](guest::Call& c) {
        if (sim::gui::Note(c.args[2]) == sim::gui::Note::WindowHide) sim::program().menu->close(guest::ptr<sim::gui::Window>(c.args[0]));
    }, 0);
    game->host.on_picture = [] {
        if (!guest::current_thread_id() || state.exchange(1)) return;
        sim::gui::MenuSystem& m = *sim::program().menu;
        before = m.count;
        const uint32_t number = m.open(sim::Rect{10, 10, 50, 50}, handler);
        m.show(int32_t(number));
        m.close(m.find(int32_t(number)));
        after = m.count;
        state = 2;
    };
    ASSERT_TRUE(game->wait([] { return state == 2; }, 10'000));
    EXPECT_EQ(before, after);
    ASSERT_FALSE(guest::has_exited()) << guest::missing_function();
    quit();
}

// Two threads change figures of the same kind at the same time: the computer players hire while the people of the city walk.
TEST_F(WithoutProgram, NoChangeOfAFigureIsLost) {
    static sim::AnimationSet* set;
    static int32_t own;
    static std::atomic<bool> stop{false}, stopped{false};
    static const guest::addr grow = guest::make_thunk("test: other figures", [](guest::Call& c) {
        std::vector<int32_t> others;
        for (int i = 0; !stop; ++i) {
            sim::AnimationSet::Position ahead{};
            bool arrived;
            set->preview(own, 0, ahead, arrived);
            if (i % 20 == 0 && others.size() < 3000) others.push_back(set->add(-1));
        }
        for (const int32_t i : others) set->remove(i);
        stopped = true;
        c.r.eax = 0;
    }, 0);
    MainThread::install();
    int lost = 0;
    MainThread::run([&] {
        sim::Game& g = *running_game();
        const sim::Locked figures(g.figures_lock());
        set = g.people().at<Person>(0)->figure()->animations().get();
        own = set->add(-1);
        guest::create_thread(grow, 0, 0x10000, false, nullptr);
        for (int i = 1; i <= 300'000; ++i) {
            set->set_position(own, i, -i);
            int32_t x = 0, y = 0;
            set->position(own, x, y);
            lost += x != i || y != -i;
        }
        stop = true;
        while (!stopped) usleep(100);
        set->remove(own);
    });
    EXPECT_EQ(lost, 0);
    ASSERT_FALSE(guest::has_exited());
    quit();
}
// Where the original crashes: somebody who has got out of the part of the map that has cells takes a step.
TEST_F(WithoutProgram, SomebodyWalksOutsideOfTheMap) {
    MainThread::install();
    MainThread::run([] {
        sim::Game& g = *running_game();
        const sim::Locked figures(g.figures_lock());
        sim::Map& m = town();
        sim::Cell* hidden = nullptr;
        for (int32_t i = 0; i < m.cell_count() && !hidden; ++i) if (!m.cell(i)->state) hidden = m.cell(i);
        ASSERT_TRUE(hidden);
        for (int32_t i = 0; i < g.people().count; ++i) {
            Person* const p = g.people().at<Person>(i);
            if (!p || !p->figure() || p->map().get() != &m) continue;
            const sim::Point before = p->position(), at = m.middle(*hidden);
            sim::Figure& f = *p->figure();
            EXPECT_FALSE(m.way_is_blocked(f, at.x - m.feet_x(), at.y - m.feet_y()));
            m.enter_cells(f, at.x - m.feet_x(), at.y - m.feet_y());
            EXPECT_EQ(f.cell(), -1);
            EXPECT_EQ(p->position().x, before.x);
            return;
        }
        FAIL() << "nobody is in the town";
    });
    ASSERT_FALSE(guest::has_exited());
    quit();
}

// Found by sanitize.py: a click on a row of the recipes that is not there any more wrote behind the list.
TEST_F(WithoutProgram, AClickOnARecipeThatIsNotShown) {
    MainThread::install();
    MainThread::run([] {
        constexpr int32_t kFirstShown = 8001;
        const auto& s = sim::town_view_state().recipes;
        ASSERT_FALSE(s.all);
        sim::on_recipe_statistics_event(*running_game()->main_window(), kFirstShown, sim::gui::Note::Button, 1);
    });
    ASSERT_FALSE(guest::has_exited());
    quit();
}
// The computer players change the small map while the main thread goes through its elements.
TEST_F(WithoutProgram, ARemovedElementStaysReadable) {
    MainThread::install();
    MainThread::run([] {
        constexpr int32_t kId = 77'777;
        sim::gui::Window& w = *running_game()->main_window();
        sim::gui::Canvas* const removed = w.add_canvas(kId, 0, 0, 8, 8);
        ASSERT_TRUE(removed);
        const size_t bytes = guest::alloc_size(guest::to_guest(removed));
        w.remove(kId);
        std::vector<guest::addr> all;
        for (int i = 0; i < 1000; ++i) all.push_back(guest::alloc(bytes));
        EXPECT_EQ(std::ranges::count(all, guest::to_guest(removed)), 0);
        for (const guest::addr a : all) guest::free(a);
    });
    quit();
}

// Found by sanitize.py in long games.
TEST_F(WithoutProgram, ARivalStopsAdvertisingWhileNoRestaurantIsShown) {
    MainThread::install();
    MainThread::run([] {
        sim::Game& g = *running_game();
        const sim::Locked figures(g.figures_lock());
        auto& a = *guest::ptr<sim::AdCampaign>(guest::alloc(sim::AdCampaign::kBytes));
        a.kind() = sim::AdCampaign::Kind::Restaurant;
        a.running() = 1;
        const auto shown = g.shown_restaurant();
        g.shown_restaurant() = nullptr;
        Person* boy = nullptr;                                  // he is asked for the restaurant that he works for
        for (int32_t i = 0; i < g.people().count && !boy; ++i) boy = g.person(i);
        ASSERT_TRUE(boy);
        const auto role = std::exchange(boy->role(), sim::Role::FlyerBoy);
        const auto doing = std::exchange(boy->state(), sim::State::Strolling);
        g.company(1)->stop_advertising(&a, false);
        boy->role() = role;
        boy->state() = doing;
        g.shown_restaurant() = shown;
        EXPECT_EQ(a.running(), 0);
    });
    ASSERT_FALSE(guest::has_exited());
    quit();
}
TEST_F(WithoutProgram, AdvertisingForARestaurantThatIsGivenUp) {
    const char* const saves = std::getenv("PC2_SAVE_DIR");
    if (!saves) GTEST_SKIP() << "PC2_SAVE_DIR is not set";
    ASSERT_NO_FATAL_FAILURE(load(fs::path(saves) / "third-quarter.piz"));
    MainThread::install();
    MainThread::run([] {
        sim::Game& g = *running_game();
        ASSERT_GT(g.company(1)->restaurants().count, 0);
        auto& a = *guest::ptr<sim::AdCampaign>(guest::alloc(sim::AdCampaign::kBytes));
        a.kind() = sim::AdCampaign::Kind::Restaurant;
        a.restaurant() = g.company(1)->restaurants().count;
        const int32_t without_praise = a.rating_for(1, 0);
        a.praises() = sim::AdCampaign::Menu;
        EXPECT_EQ(a.rating_for(1, 0), without_praise);
    });
    ASSERT_FALSE(guest::has_exited());
    quit();
}
TEST_F(WithoutProgram, TheScoreOfManyRecipesReadsNoOtherMemory) {
    MainThread::install();
    MainThread::run([] {
        constexpr int32_t kRecipes = 60;
        sim::Company& c = *running_game()->company(1);
        auto* const memory = guest::ptr<std::byte>(guest::alloc(2 * sim::Recipe::kBytes));
        ASSERT_GT(c.recipes().count, 0);
        std::memcpy(memory, c.recipes().at<sim::Recipe>(0), sim::Recipe::kBytes);
        while (c.recipes().count < kRecipes) c.recipes().add(memory);
        int32_t rating[2];
        for (const int32_t behind : {0, 100}) {
            std::fill_n(reinterpret_cast<int32_t*>(memory + sim::Recipe::kBytes), sim::Recipe::kBytes / 4, behind);
            c.add_score();
            rating[behind != 0] = c.scores().at<sim::Score>(c.scores().count - 1)->recipes.rating;
        }
        EXPECT_EQ(rating[0], rating[1]);
    });
    quit();
}
TEST_F(WithoutProgram, FindingACellReadsNoOtherMemory) {
    MainThread::install();
    MainThread::run([] {
        sim::Game& g = *running_game();
        const sim::Locked figures(g.figures_lock());
        const sim::Locked drawing(g.drawing_lock());
        sim::Map& m = town();
        const size_t count = size_t(m.cell_count()), row = size_t(m.columns());
        const auto before = m.cells();
        auto* const memory = guest::ptr<sim::Cell>(guest::alloc((count + row) * sizeof(sim::Cell)));
        std::memset(static_cast<void*>(memory), 0, row * sizeof(sim::Cell));
        std::memcpy(static_cast<void*>(memory + row), before.get(), count * sizeof(sim::Cell));
        m.cells() = memory + row;
        const sim::Cell* found[2];
        for (const int32_t other : {0, 1'000'000}) {
            for (size_t i = 0; i < row; ++i) memory[i].x = other;
            found[other != 0] = m.cell_at(1, m.cell_height() - (m.cell_height() >> 1), sim::Map::From::Map);
        }
        EXPECT_EQ(found[0], found[1]);
        m.cells() = before;
    });
    ASSERT_FALSE(guest::has_exited());
    quit();
}
TEST_F(WithoutProgram, NoWayLeadsToTheHousesWithATelephone) {
    const char* const saves = std::getenv("PC2_SAVE_DIR");
    if (!saves) GTEST_SKIP() << "PC2_SAVE_DIR is not set";
    ASSERT_NO_FATAL_FAILURE(load(fs::path(saves) / "third-quarter.piz"));
    MainThread::install();
    MainThread::run([] {
        sim::Game& g = *running_game();
        const sim::Locked figures(g.figures_lock());
        for (int32_t i = 0; i < g.people().count; ++i) {
            Person* const p = g.person(i);
            if (!p || !p->is(sim::Role::ErrandBoy) || !p->inside() || !p->pizzeria() || !p->building() || !g.restaurant_in(*p->pizzeria())) continue;
            p->map() = g.restaurant_in(*p->pizzeria())->map();
            p->building() = p->pizzeria();
            p->off_duty() = 0;
            p->sent_away() = 0;
            g.restaurant_in(*p->pizzeria())->deliveries().clear();
            g.staff().at<sim::Employee>(p->employee())->duty() = sim::Duty::AnswerPhone;
            sim::List& houses = *g.cities().at<sim::City>(p->city())->phoning_buildings();
            ASSERT_GT(houses.count, 0);
            Person* hungry = nullptr;
            for (int32_t k = 0; k < g.people().count && !hungry; ++k) if (Person* const other = g.person(k); other && other->is_guest()) hungry = other;
            ASSERT_TRUE(hungry);
            hungry->set_state(sim::State::WaitingForCourier);
            hungry->expected_rating() = 0;
            for (int32_t k = 0; k < houses.count; ++k) houses.at<sim::Building>(k)->visitors().add(uint32_t(hungry->id()));
            const auto accepted = [&] {
                p->halt();
                p->set_state(sim::State::Working);
                p->set_job(sim::Job::None);
                p->orders().clear();
                sim::step_inside(*p);
                return p->orders().count;
            };
            EXPECT_EQ(accepted(), 1);
            const int32_t door = p->building()->door();
            for (int32_t k = 0; k < houses.count; ++k) houses.at<sim::Building>(k)->door() = -1;
            p->building()->door() = door;
            EXPECT_EQ(accepted(), 0);
            hungry->set_state(sim::State::Strolling);
            return;
        }
        FAIL() << "no errand boy is at work";
    });
    ASSERT_FALSE(guest::has_exited());
    quit();
}

TEST_F(WithoutProgram, ThePageOfARestaurantThatIsGivenUp) {
    MainThread::install();
    MainThread::run([] {
        constexpr int32_t kBranchAfter = 8005;
        sim::Game& g = *running_game();
        const auto shown = g.shown_building();
        sim::Building* free = nullptr;
        for (int32_t i = 0; i < g.played_city().buildings().count && !free; ++i)
            if (auto* const b = g.played_city().buildings().at<sim::Building>(i); !g.company_or_none(b->company())) free = b;
        ASSERT_TRUE(free);
        g.shown_building() = free;
        sim::on_branch_event(*g.main_window(), kBranchAfter, sim::gui::Note::Button, 0);
        g.shown_building() = shown;
    });
    ASSERT_FALSE(guest::has_exited());
    quit();
}
TEST_F(WithoutProgram, SomebodyLooksForWorkInATownWithoutAdministration) {
    MainThread::install();
    MainThread::run([] {
        sim::Game& g = *running_game();
        const sim::Locked figures(g.figures_lock());
        std::vector<sim::Building*> closed;
        for (int32_t i = 0; i < g.played_city().buildings().count; ++i)
            if (auto* const b = g.played_city().buildings().at<sim::Building>(i); b->type() == sim::BuildingType::Administration) closed.push_back(b);
        for (sim::Building* const b : closed) b->type() = sim::BuildingType::Ruin;
        Person& p = sim::new_person(sim::Role::JobSeeker, g.current_city());
        for (sim::Building* const b : closed) b->type() = sim::BuildingType::Administration;
        ASSERT_TRUE(p.home());
        EXPECT_EQ(p.home()->type(), sim::BuildingType::Residence);
        p.remove_figure();
    });
    ASSERT_FALSE(guest::has_exited());
    quit();
}
TEST_F(WithoutProgram, APageAboutNothing) {
    MainThread::install();
    MainThread::run([] {
        sim::Game& g = *running_game();
        const int32_t before = g.page_state();
        for (const int32_t subject : {0, 27, 33}) EXPECT_FALSE(sim::program().menu->find(int32_t(sim::open_subject(g, sim::Subject(subject))))) << subject;
        g.page_state() = before;
    });
    ASSERT_FALSE(guest::has_exited());
    quit();
}
TEST_F(WithoutProgram, AHouseToRentInAnEarlierGame) {
    MainThread::install();
    MainThread::run([] {
        sim::Game& g = *running_game();
        auto& state = sim::town_view_state().rent;
        auto* const old = guest::ptr<sim::Building>(guest::alloc(sim::Building::kBytes));
        std::memset(static_cast<void*>(old), 0, sim::Building::kBytes);
        old->city() = 99;
        std::vector<std::pair<sim::Building*, sim::BuildingType>> rented;
        for (int32_t i = 0; i < g.played_city().buildings().count; ++i)
            if (auto* const b = g.played_city().buildings().at<sim::Building>(i); b->type() >= sim::BuildingType::EmptyRestaurant && b->type() <= sim::BuildingType::EmptyWarehouse3)
                rented.emplace_back(b, std::exchange(b->type(), sim::BuildingType::Residence));
        const auto shown = g.shown_building();
        g.shown_building() = nullptr;
        state.building = old;
        sim::fill_rent_building(*g.main_window(), false);
        EXPECT_FALSE(state.building);
        EXPECT_FALSE(g.shown_building());
        sim::end_rent_building();
        g.shown_building() = shown;
        for (const auto& [b, type] : rented) b->type() = type;
    });
    ASSERT_FALSE(guest::has_exited());
    quit();
}
TEST_F(WithoutProgram, TheWaysOfAChangedRoomStayReadable) {
    const char* const saves = std::getenv("PC2_SAVE_DIR");
    if (!saves) GTEST_SKIP() << "PC2_SAVE_DIR is not set";
    ASSERT_NO_FATAL_FAILURE(load(fs::path(saves) / "third-quarter.piz"));
    MainThread::install();
    MainThread::run([] {
        sim::Game& g = *running_game();
        const sim::Locked figures(g.figures_lock());
        ASSERT_GT(g.company(1)->restaurants().count, 0);
        sim::Map& room = *g.company(1)->restaurants().at<Restaurant>(0)->map();
        const guest::addr old = sim::address_of(room.footpaths().get());
        const size_t bytes = guest::alloc_size(old);
        room.build_footpaths();
        std::vector<guest::addr> all;
        for (int i = 0; i < 100; ++i) all.push_back(guest::alloc(bytes));
        EXPECT_EQ(std::ranges::count(all, old), 0);
        EXPECT_NE(sim::address_of(room.footpaths().get()), old);
        for (const guest::addr a : all) guest::free(a);
    });
    quit();
}

TEST_F(WithoutProgram, TheBalanceOfARestaurantThatIsGone) {
    MainThread::install();
    MainThread::run([] {
        constexpr int32_t kNextQuarter = 1208;
        sim::gui::Window& w = *running_game()->main_window();
        sim::fill_balance(w);
        auto& chosen = sim::town_view_state().balance.restaurant;
        const int32_t before = chosen;
        for (const int32_t gone : {999, 199'999}) {
            chosen = gone;                                      // by position and by number
            sim::on_balance_statistics_event(w, kNextQuarter, sim::gui::Note::Button, 0);
            EXPECT_EQ(chosen, sim::kAll);
        }
        chosen = before;
    });
    ASSERT_FALSE(guest::has_exited());
    quit();
}

// The town was black until the thread that draws it had its first turn, most of all after loading.
class OpeningTown : public WithoutProgram {
protected:
    static inline std::atomic<int> black{0}, pictures{0};       // of a town or restaurant
    bool enter() override {
        game->host.on_picture = [] {
            static app::Picture p;                              // one thread shows at a time
            if (!game->host.frames.take(p) || !game->running()) return;
            const auto is_black = [](int left, int right) {
                for (int y = 20; y < 520; ++y) for (int x = left; x < right; ++x) if (p.pixels[size_t(y * p.width + x)]) return false;
                return true;
            };
            ++pictures;
            if (is_black(20, 560) && !is_black(620, 780)) ++black;
        };
        return game->new_game();
    }
    // Long enough for a black picture to be seen, and for the first one of the town.
    void expect_no_black(const char* when) {
        const int before = pictures;
        game->pause(1500);
        EXPECT_GT(pictures, before) << when;
        EXPECT_EQ(black.exchange(0), 0) << when;
    }
};
TEST_F(OpeningTown, IsNeverBlack) {
    const char* const saves = std::getenv("PC2_SAVE_DIR");
    if (!saves) GTEST_SKIP() << "PC2_SAVE_DIR is not set";
    expect_no_black("a new game");
    MainThread::install();
    User user(1);
    game::set_redraw_period(1000);                              // the thread that draws has its turn much later than the windows
    expect_no_black("the town goes on");
    ASSERT_NO_FATAL_FAILURE(load(fs::path(saves) / "third-quarter.piz"));
    expect_no_black("a loaded game");
    for (const int32_t other : {sim::Game::PizzaView, sim::Game::StatisticsView, sim::Game::SystemView}) {
        SCOPED_TRACE(other);
        ASSERT_TRUE(user.go(other));
        game->pause(200);
        ASSERT_TRUE(user.go(sim::Game::CityView));
        expect_no_black("back from a page");
    }
    ASSERT_TRUE(user.enter(0, 0));
    expect_no_black("a restaurant");
    ASSERT_TRUE(user.go(sim::Game::CityView));
    expect_no_black("out of a restaurant");
    // The windows answer before the town is seen, and a page that he opens meanwhile does not wait for it.
    // The town is often drawn before anyone can look, so this takes a few attempts.
    bool waits = false;
    for (int attempt = 0; attempt < 30 && !waits; ++attempt) {
        ASSERT_TRUE(user.go(sim::Game::PizzaView));
        game->pause(1100);
        ASSERT_TRUE(user.go(sim::Game::CityView));
        waits = MainThread::get([] { return sim::waits_for_map(*running_game()); });
    }
    EXPECT_TRUE(waits);
    const int before = pictures;
    constexpr sim::Point kStatistics{737, 197};                 // the button of the town's window
    user.click(kStatistics.x, kStatistics.y);
    EXPECT_TRUE(shows(sim::Game::StatisticsView));
    EXPECT_FALSE(MainThread::get([] { return sim::waits_for_map(*running_game()); }));
    EXPECT_TRUE(game->wait([&] { return pictures > before; }, 5000));
    quit();
}

int main(int argc, char** argv) {
    testing::InitGoogleTest(&argc, argv);
    const int result = RUN_ALL_TESTS();
    std::fflush(nullptr);
    _exit(result);
}
