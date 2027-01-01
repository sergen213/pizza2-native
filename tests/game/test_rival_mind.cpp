// Somebody else decides for the computer players of a real game: sim/rival_mind.h.
#include <gtest/gtest.h>
#include <algorithm>
#include <atomic>
#include <map>
#include <mutex>
#include <random>
#include <set>
#include <unistd.h>
#include "live_game.h"
#include "sim/ad_campaign.h"
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/game_queries.h"
#include "sim/host.h"
#include "sim/items.h"
#include "sim/person.h"
#include "sim/player.h"
#include "sim/recipe.h"
#include "sim/restaurant.h"
#include "sim/rival_mind_state.h"

using namespace pc2;
using namespace pc2::live;
namespace fs = std::filesystem;
namespace {
using sim::City, sim::Company, sim::Move, sim::MindView, sim::MoveResult, sim::Restaurant, sim::Rivals;
using Kind = Move::Kind;
using Sabotage = Move::Sabotage;
using enum MoveResult::Kind;

// Plays by a script. Work for the thread of the computer players is done when that thread asks for the state.
class Script : public sim::RivalMind {
public:
    std::function<State(int32_t)> answer = [](int32_t) { return State::Absent; };
    std::function<Move(int32_t)> choose = [](int32_t) { return Move{}; };
    std::mutex lock;
    std::map<int32_t, MindView> views;
    std::vector<MoveResult> results;
    std::atomic<int> looks{0}, forgets{0}, asked{0};
    std::atomic<int64_t> slowest_us{0};

    State state(int32_t player) override {
        ++asked;
        if (const std::function<void()>* const w = work_.exchange(nullptr)) { (*w)(); done_ = true; }
        const State s = answer(player);
        began_ = clock::now();
        return s;
    }
    void look(MindView&& v) override {
        const int64_t us = std::chrono::duration_cast<std::chrono::microseconds>(clock::now() - began_).count();
        slowest_us = std::max(slowest_us.load(), us);
        const std::lock_guard l(lock);
        views[v.player] = std::move(v);
        ++looks;
    }
    Move take(int32_t player) override { return choose(player); }
    void tell(int32_t, MoveResult&& r) override { const std::lock_guard l(lock); results.push_back(std::move(r)); }
    void forget_everything() override { ++forgets; }

    void run(const std::function<void()>& work) {
        done_ = false;
        work_ = &work;
        ASSERT_TRUE(live::Game::wait([&] { return done_.load(); }, 30'000)) << "the computer players do not think";
    }
private:
    std::atomic<const std::function<void()>*> work_{nullptr};
    std::atomic<bool> done_{false};
    clock::time_point began_;
};

class RivalMindTest : public testing::Test {
protected:
    static inline live::Game* game;                 // these two outlive the test: threads of the game run until the process ends
    static inline Script* mind;
    fs::path dir;
    void SetUp() override {
        const char* const original = std::getenv("PC2_GAME_DIR");
        const char* const saves = std::getenv("PC2_SAVE_DIR");
        if (!original || !saves) GTEST_SKIP() << "PC2_GAME_DIR or PC2_SAVE_DIR is not set";
        dir = fs::temp_directory_path() / ("pc2-rival-mind-" + std::to_string(getpid()));
        fs::create_directories(dir);
        game = new live::Game;
        mind = new Script;
        sim::set_rival_mind(mind);
        ASSERT_TRUE(game->start(original, dir)) << game->error;
        ASSERT_TRUE(game->new_game());
        ASSERT_TRUE(live::Game::wait([] { return mind->forgets > 0; }, 30'000)) << "a new game has to be told";
        load(fs::path(saves) / "third-quarter.piz");
    }
    void TearDown() override { if (!dir.empty()) { std::error_code ec; fs::remove_all(dir, ec); } }
    void load(const fs::path& file) {
        const fs::path quick = dir / "Save" / "Games" / "save_999.piz";
        fs::create_directories(quick.parent_path());
        fs::copy_file(file, quick, fs::copy_options::overwrite_existing);
        const auto year = []() -> uint16_t& { return sim::game().clock().year; };
        const int before = mind->forgets;
        year() = 60'000;                            // only the loaded game has another one
        game::request_quick_load();
        ASSERT_TRUE(live::Game::wait([&] { return live::Game::running() && live::Game::view() == 1 && year() != 60'000; }, 60'000));
        ASSERT_TRUE(live::Game::wait([&] { return mind->forgets > before; }, 30'000)) << "a loaded game has to be told";
    }
    static void play_hours(int hours) {
        const uint32_t end = sim::game().clock().total_hours + uint32_t(hours);
        game::set_speed(8);
        EXPECT_TRUE(live::Game::wait([&] { return live::Game::running() && sim::game().clock().total_hours >= end; }, hours * 37'500 / 8 * 4 + 20'000));
        game::set_speed(1);
    }
    static Rivals& rivals() { return *sim::game().rivals(); }
    // A computer player in business.
    static int32_t player() {
        for (int32_t p = 0; p < Rivals::kPlayers; ++p) {
            sim::Rival& r = rivals().rival(p);
            if (r.exists() && r.is_computer() && r.state() != sim::Plan::CloseDown && r.company()->restaurants().count) return p;
        }
        return -1;
    }
    static Company& company() { return *rivals().rival(player()).company(); }
    static Restaurant& place(int32_t i = 0) { return *company().restaurants().at<Restaurant>(i); }
    static City& city() { return sim::game().played_city(); }
    static MoveResult make(Move m) {
        MoveResult r = rivals().make_move(player(), m);
        std::cout << "move " << int(m.kind) << ": " << int(r.kind) << " " << r.reason << "\n";
        return r;
    }
    static void rich() { company().money() = 5'000'000; }
    static void level(int32_t n) {
        if (!company().level()) rivals().give_headquarters(company(), city(), n);
        city().headquarters_level()[company().number()] = n;
    }
    static void hire(sim::Role role, int count) {
        for (int i = 0; i < count; ++i) if (sim::Person* const p = sim::find_person(sim::game(), role, true)) company().hire(p->id(), role);
    }
    static Restaurant* victim() {
        for (int32_t i = 0; i < sim::kCompanies; ++i) {
            Company* const c = sim::game().company_or_none(i);
            if (!c || c == &company()) continue;
            for (Restaurant* r : sim::items<Restaurant>(c->restaurants())) if (!r->closed() && !r->building()->hours_of_work() && !r->pending_change()) return r;
        }
        return nullptr;
    }
};
} // namespace

TEST_F(RivalMindTest, SeesTheGame) {
    MindView v;
    mind->run([&] { rich(); level(6); v = rivals().view_for(player()); });
    EXPECT_FALSE(v.company.empty()); EXPECT_FALSE(v.name.empty());
    EXPECT_EQ(v.headquarters_level, 6);
    ASSERT_FALSE(v.places.empty());
    std::set<int32_t> numbers;
    for (const auto& p : v.places) {
        EXPECT_FALSE(p.name.empty()); EXPECT_FALSE(p.district.empty());
        EXPECT_TRUE(numbers.insert(p.number).second);
    }
    EXPECT_FALSE(v.sites.empty()); EXPECT_LE(v.sites.size(), 8u);
    for (const auto& s : v.sites) { EXPECT_TRUE((s.price > 0) != (s.rent > 0)); EXPECT_GT(s.guests_nearby, 0); }
    ASSERT_FALSE(v.others.empty());
    int users = 0;
    for (const auto& o : v.others) {
        users += o.is_user;
        for (const auto& p : o.places) { EXPECT_TRUE(numbers.insert(p.number).second); EXPECT_GE(p.rating, 0); EXPECT_LE(p.rating, 100); }
    }
    EXPECT_EQ(users, 1);
    EXPECT_EQ(v.guests.size(), 8u); EXPECT_EQ(v.styles.size(), 4u);
    EXPECT_TRUE(v.news.empty());
    // Every number leads back to its restaurant.
    mind->run([&] { for (const int32_t n : numbers) EXPECT_EQ(sim::mind_number(*sim::restaurant_with_mind_number(n)), n); });
    // What changed is told once.
    mind->run([&] {
        rivals().view_for(player());            // the built-in computer player may have done something since the last one
        ++place().stars();
        ++place().visits_by_punks();
        v = rivals().view_for(player());
        EXPECT_EQ(v.news.size(), 2u);
        EXPECT_TRUE(rivals().view_for(player()).news.empty());
    });
    // Asked for many views while the game runs.
    mind->answer = [](int32_t p) { return p == player() ? sim::RivalMind::State::WantsView : sim::RivalMind::State::Absent; };
    ASSERT_TRUE(live::Game::wait([] { return mind->looks > 10; }, 60'000));
    std::cout << "slowest view " << mind->slowest_us / 1000.0 << " ms\n";
}

TEST_F(RivalMindTest, EveryMoveWorks) {
    mind->answer = [](int32_t p) { return p == player() ? sim::RivalMind::State::Thinking : sim::RivalMind::State::Absent; };
    ASSERT_TRUE(live::Game::wait([] { return sim::mind_decides(player()); }, 20'000));
    mind->run([&] {
        rich(); level(6);
        Company& c = company();
        const MindView v = rivals().view_for(player());
        // Opening: one to rent, one to buy
        for (const bool rents : {true, false}) {
            const auto site = std::ranges::find_if(v.sites, [&](const auto& s) { return (s.rent > 0) == rents; });
            ASSERT_NE(site, v.sites.end());
            const int32_t before = c.restaurants().count;
            const double money = c.money();
            ASSERT_EQ(make({.kind = Kind::OpenRestaurant, .site = site->number, .style = 2, .grade = 1}).kind, Done);
            ASSERT_EQ(c.restaurants().count, before + 1);
            Restaurant& r = place(before);
            EXPECT_EQ(r.bought() != 0, !rents);
            EXPECT_LE(c.money(), money - (rents ? site->rent : site->price) + 1);
            EXPECT_EQ(sim::ordered_by_mind(r, {}).style, 2);
            EXPECT_EQ(make({.kind = Kind::OpenRestaurant, .site = site->number}).kind, Impossible) << "taken";
        }
        // Prices: exactly the part of the computer player's own ones, also after he has chosen new ones
        Restaurant& r = place();
        const int32_t number = sim::mind_number(r);
        ASSERT_EQ(make({.kind = Kind::SetPrices, .restaurant = number, .percent = 200}).kind, Done);
        const auto own = [&] { return sim::mind_memory(player()).prices.at(number); };
        EXPECT_EQ(r.margin_percent(), own().own_percent * 2);
        rivals().set_prices(r);
        EXPECT_EQ(r.margin_percent(), own().own_percent * 2);
        EXPECT_LE(own().own_percent, 150);
        EXPECT_EQ(make({.kind = Kind::SetPrices, .restaurant = number, .percent = 100}).kind, Impossible) << "twice in a day";
        sim::mind_memory(player()).prices.at(number).next_change = 0;
        ASSERT_EQ(make({.kind = Kind::SetPrices, .percent = 100}).kind, Done);
        EXPECT_LE(r.margin_percent(), 150);
        EXPECT_EQ(r.margin_percent(), own().own_percent);
        // Recipes
        for (int32_t i = c.recipes().count; i-- > 0;) if (c.recipes_on_menu() > 10) c.put_on_menu(c.recipes().at<sim::Recipe>(i), false);
        const int32_t menu = c.recipes_on_menu();
        ASSERT_EQ(make({.kind = Kind::InventRecipe, .guests = 3}).kind, Done);
        EXPECT_EQ(c.recipes_on_menu(), menu + 1);
        EXPECT_EQ(c.recipes().at<sim::Recipe>(c.recipes().count - 1)->target_group(), 3);
        ASSERT_EQ(make({.kind = Kind::InventRecipe, .restaurant = number}).kind, Done);
        // Advertising
        ASSERT_EQ(make({.kind = Kind::Advertise, .restaurant = number, .money = 1'234}).kind, Done);
        sim::AdCampaign& a = *c.advertising_of(r.number());
        EXPECT_TRUE(a.running()); EXPECT_EQ(a.daily_cost(), 1'234);
        ASSERT_EQ(make({.kind = Kind::Advertise, .restaurant = number, .money = 0}).kind, Done);
        EXPECT_FALSE(a.running());
        // Posters: fewer and more of them
        const auto posters = [&] { int n = 0; for (sim::AdCampaign* p : sim::items<sim::AdCampaign>(c.campaigns())) n += p->kind() == sim::AdCampaign::Kind::Poster && p->restaurant() == r.number(); return n; };
        const auto walls = int32_t(rivals().poster_walls(r).size() + size_t(posters()));
        ASSERT_EQ(make({.kind = Kind::PutUpPosters, .restaurant = number, .posters = 0}).kind, Done);
        EXPECT_EQ(posters(), 0);
        EXPECT_EQ(int32_t(rivals().poster_walls(r).size()), walls);
        if (walls) {
            ASSERT_EQ(make({.kind = Kind::PutUpPosters, .restaurant = number, .posters = 1}).kind, Done);
            EXPECT_EQ(posters(), 1);
        }
        // The mayor
        ASSERT_EQ(make({.kind = Kind::BribeMayor, .money = 90'000}).kind, Done);
        EXPECT_EQ(city().mayor_donations()[c.number()], 90'000u);
        EXPECT_EQ(city().best_sponsor(), c.number());
        ASSERT_EQ(make({.kind = Kind::BribeMayor, .money = 0}).kind, Done);
        EXPECT_EQ(city().mayor_donations()[c.number()], 0u);
        // Police
        const int32_t stations = city().count(sim::BuildingType::Police);
        if (stations < Rivals::kMostStations) {
            ASSERT_EQ(make({.kind = Kind::BuildPoliceStation}).kind, Done);
            EXPECT_EQ(city().count(sim::BuildingType::Police), stations + 1);
        }
        // Gangsters
        for (int32_t i = c.staff().count; i-- > 0;) c.dismiss(c.staff().at<sim::Henchman>(i)->person);
        ASSERT_EQ(make({.kind = Kind::HireGangster}).kind, Done);
        EXPECT_EQ(c.available(int32_t(sim::Role::Gangster)), 1);
        c.gangster_level() = 1;
        ASSERT_EQ(make({.kind = Kind::TrainGangsters}).kind, Done);
        EXPECT_EQ(c.gangster_level(), 2);
        // Rooms: at once when nobody is there
        r.pending_change() = Restaurant::NoChange;
        ASSERT_EQ(make({.kind = Kind::Furnish, .restaurant = number, .style = 3, .grade = 2}).kind, Done);
        EXPECT_EQ(r.pending_change(), Restaurant::FurnishAs);
        EXPECT_EQ(make({.kind = Kind::Furnish, .restaurant = number, .style = 3}).kind, Impossible) << "twice";
        // Headquarters
        city().headquarters_level()[c.number()] = 1;
        c.headquarters()->hours_of_work() = 0;
        ASSERT_EQ(make({.kind = Kind::BuildHeadquarters}).kind, Done);
        EXPECT_GT(c.headquarters()->hours_of_work(), 0);
        EXPECT_EQ(make({.kind = Kind::BuildHeadquarters}).kind, Impossible);
        EXPECT_EQ(make({.kind = Kind::Wait, .hours = 5}).kind, Done);
        EXPECT_EQ(sim::mind_memory(player()).waits_until, int32_t(sim::game().clock().total_hours) + 5);
    });
    // The guests leave, then the room is furnished as it was ordered.
    game::set_speed(8);
    // The order is taken back first, with the old furniture still there; the house is locked until everything is done.
    EXPECT_TRUE(live::Game::wait([] { return !place().is_locked() && !place().closed() && place().furniture().count > 7; }, 60'000));
    EXPECT_EQ(place().pending_change(), Restaurant::NoChange);
    EXPECT_EQ(place().style(), 3);
    EXPECT_GT(place().furniture().count, 7);
    mind->run([&] {
        level(6);
        Restaurant& r = place();
        r.size() = std::min(r.size(), 1);
        const int32_t number = sim::mind_number(r);
        ASSERT_EQ(make({.kind = Kind::Enlarge, .restaurant = number}).kind, Done);
        EXPECT_EQ(r.pending_change(), Restaurant::Enlarge);
        Restaurant& other = place(1);
        other.opened_on() = 0;
        other.building()->hours_of_work() = 0;
        ASSERT_EQ(make({.kind = Kind::CloseRestaurant, .restaurant = sim::mind_number(other)}).kind, Done);
        EXPECT_EQ(other.pending_change(), Restaurant::Hold);
    });
}

TEST_F(RivalMindTest, ClosingRestaurantsKeepsOneInBusiness) {
    mind->run([] {
        rich();
        if (company().restaurants().count == 1) {
            const auto v = rivals().view_for(player());
            ASSERT_FALSE(v.sites.empty());
            ASSERT_EQ(make({.kind = Kind::OpenRestaurant, .site = v.sites.front().number}).kind, Done);
        }
        const int32_t count = company().restaurants().count;
        ASSERT_GE(count, 2);
        for (Restaurant* r : sim::items<Restaurant>(company().restaurants())) {
            r->opened_on() = 0;
            r->building()->hours_of_work() = 0;
            r->pending_change() = Restaurant::NoChange;
        }
        // One answer, before the sweep that removes restaurants with no guests left.
        for (int32_t i = count - 1; i > 0; --i) {
            ASSERT_EQ(make({.kind = Kind::CloseRestaurant, .restaurant = sim::mind_number(place(i))}).kind, Done);
            ASSERT_EQ(place(i).pending_change(), Restaurant::Hold);
        }
        EXPECT_FALSE(std::ranges::contains(rivals().view_for(player()).possible, Kind::CloseRestaurant));
        const Move last{.kind = Kind::CloseRestaurant, .restaurant = sim::mind_number(place())};
        EXPECT_EQ(make(last).kind, Impossible);
        EXPECT_EQ(place().pending_change(), Restaurant::NoChange);
        place(1).pending_change() = Restaurant::BlowUp;
        EXPECT_EQ(make(last).kind, Impossible);
        EXPECT_EQ(place().pending_change(), Restaurant::NoChange);
    });
}

TEST_F(RivalMindTest, EverySabotageWorks) {
    std::map<Sabotage, int> happened;
    mind->answer = [](int32_t p) { return p == player() ? sim::RivalMind::State::Thinking : sim::RivalMind::State::Absent; };
    mind->run([&] {
        rich(); level(6);
        Restaurant* const r = victim();
        ASSERT_NE(r, nullptr);
        Company& theirs = *sim::game().company_or_none(r->company());
        rivals().give_headquarters(theirs, city(), 1);
        hire(sim::Role::Courier, 12);
        hire(sim::Role::Gangster, 12);
        r->earn(int(sim::Income::Other), 900'000, sim::game().quarter() - 1);     // otherwise nobody would sell him protection
    });
    game::set_speed(8);
    ASSERT_TRUE(live::Game::wait([] { return company().idle(sim::Role::Courier) >= 6 && company().idle(sim::Role::Gangster) >= 6; }, 120'000)) << company().idle(sim::Role::Courier) << " couriers, " << company().idle(sim::Role::Gangster) << " gangsters";
    // The town has one official for every office and sends them out itself; an inspection needs one who is free.
    ASSERT_TRUE(live::Game::wait([] { return sim::find_official(sim::game(), 0) && sim::find_official(sim::game(), 1); }, 120'000));
    game::set_speed(1);
    mind->run([&] {
        rich(); level(6);
        Company& c = company();
        Restaurant* const r = victim();
        ASSERT_NE(r, nullptr);
        for (int32_t& percent : city().official_consent()[c.number()]) percent = 100;
        for (sim::Shift* s : sim::items<sim::Shift>(r->staff())) { s->employee->base_health() = 10; s->slot = (sim::game().clock().hour / 3 + 6) % 8; }
        for (int32_t s = 0; s < Move::kSabotages; ++s) for (int attempt = 0; attempt < 40 && !happened[Sabotage(s)]; ++attempt) {
            rich();
            rivals().rival(player()).next_annoyance() = 0;
            for (int i = 0; i < 4; ++i) r->official_expected()[i] = 0;
            const MoveResult result = make({.kind = Kind::Sabotage, .restaurant = sim::mind_number(*r), .sabotage = Sabotage(s)});
            EXPECT_NE(result.kind, Impossible) << result.reason;
            if (result.kind != Done) continue;
            ++happened[Sabotage(s)];
            const MoveResult next = make({.kind = Kind::Sabotage, .restaurant = sim::mind_number(*r), .sabotage = Sabotage(s)});
            EXPECT_EQ(next.kind, Impossible) << "nobody may do it twice without a rest";
        }
    });
    for (int32_t s = 0; s < Move::kSabotages; ++s) EXPECT_EQ(happened[Sabotage(s)], 1) << s;
}

TEST_F(RivalMindTest, RefusesWhatBreaksARule) {
    mind->run([&] {
        level(0);
        Company& c = company();
        const int32_t own = sim::mind_number(place()), theirs = sim::mind_number(*victim());
        const auto refused = [&](const char* why, Move m) {
            const double money = c.money();
            const MoveResult r = make(m);
            EXPECT_EQ(r.kind, Impossible) << r.reason;
            EXPECT_NE(r.reason.find(why), std::string::npos) << r.reason;
            EXPECT_EQ(c.money(), money);
        };
        rich();
        refused("no such move", {.kind = Kind(99)});
        refused("no such move", {.kind = Kind(-1)});
        refused("no site", {.kind = Kind::OpenRestaurant, .site = 1'000'000});
        refused("no site", {.kind = Kind::OpenRestaurant, .site = -1});
        refused("taken", {.kind = Kind::OpenRestaurant, .site = city().position_of(place().building().get())});
        refused("style", {.kind = Kind::OpenRestaurant, .site = 1, .style = 9});
        for (const Kind k : {Kind::Furnish, Kind::SetPrices, Kind::InventRecipe})
            for (const int32_t n : {theirs, 0, -7, 123'456}) refused("not one of yours", {.kind = k, .restaurant = n});
        refused("level 1", {.kind = Kind::Enlarge, .restaurant = own});
        refused("level 1", {.kind = Kind::Advertise, .restaurant = own, .money = 100});
        refused("level 5", {.kind = Kind::HireGangster});
        refused("level 5", {.kind = Kind::TrainGangsters});
        refused("level 1", {.kind = Kind::Sabotage, .restaurant = theirs});
        refused("percent", {.kind = Kind::SetPrices, .percent = 20});
        refused("percent", {.kind = Kind::SetPrices, .percent = 1'000});
        refused("no guests", {.kind = Kind::InventRecipe, .guests = 8});
        refused("0 to", {.kind = Kind::BribeMayor, .money = -5});
        refused("1 to", {.kind = Kind::Wait, .hours = 0});
        refused("1 to", {.kind = Kind::Wait, .hours = 500});
        place().opened_on() = sim::game().quarter();
        if (c.restaurants().count > 1) refused("new", {.kind = Kind::CloseRestaurant, .restaurant = own});
        else refused("open another one", {.kind = Kind::CloseRestaurant, .restaurant = own});
        level(3);
        rivals().rival(player()).next_annoyance() = 0;
        refused("own", {.kind = Kind::Sabotage, .restaurant = own});
        refused("no restaurant", {.kind = Kind::Sabotage, .restaurant = 5'999});
        refused("level 5", {.kind = Kind::Sabotage, .restaurant = theirs, .sabotage = Sabotage::Kidnapping});
        refused("no such sabotage", {.kind = Kind::Sabotage, .restaurant = theirs, .sabotage = Sabotage(50)});
        rivals().rival(player()).next_annoyance() = int32_t(sim::game().clock().total_hours) + 9;
        refused("wait 9 hours", {.kind = Kind::Sabotage, .restaurant = theirs});
        refused("0 to", {.kind = Kind::Advertise, .restaurant = own, .money = 6'000});
        place().size() = 2;
        refused("largest", {.kind = Kind::Enlarge, .restaurant = own});
        // Without money
        const MindView v = rivals().view_for(player());
        c.money() = 3;
        ASSERT_FALSE(v.sites.empty());
        place().pending_change() = Restaurant::NoChange;
        refused("not enough money", {.kind = Kind::OpenRestaurant, .site = v.sites[0].number});
        refused("not enough money", {.kind = Kind::Furnish, .restaurant = own, .style = 1});
        refused("not enough money", {.kind = Kind::BuildHeadquarters});
        refused("not enough money", {.kind = Kind::BribeMayor, .money = 90'000});
        refused("not enough money", {.kind = Kind::Advertise, .restaurant = own, .money = 500});
        // A full company
        rich();
        const int32_t count = c.restaurants().count, live = c.restaurants().live;
        c.restaurants().count = Rivals::kMostRestaurants;
        EXPECT_NE(rivals().why_not(player(), Kind::OpenRestaurant), "");
        c.restaurants().count = count; c.restaurants().live = live;
        c.money() = 50'000;
    });
}

// A company whose mind never answers goes on with its business and does nothing else.
TEST_F(RivalMindTest, DaysWithoutAnAnswer) {
    mind->answer = [](int32_t) { return sim::RivalMind::State::Thinking; };
    ASSERT_TRUE(live::Game::wait([] { return sim::mind_decides(player()); }, 20'000));
    struct State { int32_t restaurants, headquarters, stations; uint32_t mayor; int32_t annoyances; };
    const auto look = [] { return State{company().restaurants().count, company().level(), city().count(sim::BuildingType::Police), city().mayor_donations()[company().number()], company().annoyances()}; };
    State before{}, after{};
    mind->run([&] { rich(); before = look(); });
    play_hours(36);
    mind->run([&] {
        after = look();
        EXPECT_GT(company().money(), 0);
        int guests = 0;
        for (Restaurant* r : sim::items<Restaurant>(company().restaurants())) {
            EXPECT_GT(r->staff().count, 0);
            for (int g = 0; g < 8; ++g) for (int s = 0; s < 8; ++s) guests += r->guests_yesterday()[g][s] + r->guests_today()[g][s];
        }
        EXPECT_GT(guests, 0);
    });
    EXPECT_EQ(after.restaurants, before.restaurants);
    EXPECT_EQ(after.headquarters, before.headquarters);
    EXPECT_EQ(after.mayor, before.mayor);
    EXPECT_EQ(after.annoyances, before.annoyances);
    EXPECT_TRUE(mind->results.empty());
}

TEST_F(RivalMindTest, ADayOfNonsense) {
    static std::mt19937 dice(4711);
    static const auto draw = [](int32_t low, int32_t high) { return std::uniform_int_distribution(low, high)(dice); };
    mind->answer = [](int32_t) { return draw(0, 3) ? sim::RivalMind::State::HasMove : draw(0, 5) ? sim::RivalMind::State::WantsView : sim::RivalMind::State::Thinking; };
    mind->choose = [](int32_t player) {
        Move m;
        m.kind = Kind(draw(-1, Move::kKinds));
        std::vector<int32_t> numbers{-1, 0, draw(-5'000, 5'000)}, sites{-1, draw(0, 700)};
        {
            const std::lock_guard l(mind->lock);
            if (const auto v = mind->views.find(player); v != mind->views.end()) {
                for (const auto& p : v->second.places) numbers.push_back(p.number);
                for (const auto& o : v->second.others) for (const auto& p : o.places) numbers.push_back(p.number);
                for (const auto& s : v->second.sites) sites.push_back(s.number);
            }
        }
        m.restaurant = numbers[size_t(draw(0, int32_t(numbers.size()) - 1))];
        m.site = sites[size_t(draw(0, int32_t(sites.size()) - 1))];
        m.style = draw(-2, 5); m.grade = draw(-2, 4); m.percent = draw(0, 300); m.guests = draw(-2, 9);
        m.money = draw(-100, 12'000); m.hours = draw(-1, 3); m.sabotage = Sabotage(draw(-1, Move::kSabotages));
        return m;
    };
    mind->run([] { rich(); level(6); hire(sim::Role::Courier, 5); hire(sim::Role::Gangster, 5); for (int32_t p = 0; p < Rivals::kPlayers; ++p) rivals().rival(p).next_annoyance() = 0; });
    play_hours(24);
    mind->answer = [](int32_t) { return sim::RivalMind::State::Absent; };
    std::map<std::pair<int, int>, int> counts;
    const std::lock_guard l(mind->lock);
    for (const MoveResult& r : mind->results) {
        ++counts[{int(r.move.kind), int(r.kind)}];
        if (r.kind != Done) { EXPECT_FALSE(r.reason.empty()); }
        if (r.move.kind == Kind::Sabotage) std::cout << int(r.move.sabotage) << " " << r.reason << "\n";
    }
    for (const auto& [k, n] : counts) std::cout << "move " << k.first << " result " << k.second << ": " << n << "\n";
    EXPECT_GT(mind->results.size(), 200u);
}

// Moves that were thought of before a company was lost or another game was loaded do nothing.
TEST_F(RivalMindTest, NoStaleMoves) {
    static std::atomic<int32_t> lost{-1};
    mind->run([&] { lost = player(); rivals().close_down(company()); });
    mind->answer = [](int32_t p) { return p == lost ? sim::RivalMind::State::HasMove : sim::RivalMind::State::Absent; };
    mind->choose = [](int32_t) { return Move{.kind = Kind::BuildHeadquarters}; };
    ASSERT_TRUE(live::Game::wait([] { const std::lock_guard l(mind->lock); return !mind->results.empty(); }, 20'000));
    mind->answer = [](int32_t) { return sim::RivalMind::State::Absent; };
    EXPECT_EQ(mind->results[0].kind, Impossible);
    EXPECT_FALSE(sim::mind_decides(lost));
    const int before = mind->forgets;
    load(fs::path(std::getenv("PC2_SAVE_DIR")) / "campaign-london.piz");
    EXPECT_GT(mind->forgets, before);
}

// The threads of the game are still running at the end.
int main(int argc, char** argv) {
    testing::InitGoogleTest(&argc, argv);
    const int result = RUN_ALL_TESTS();
    std::fflush(nullptr);
    _exit(result);
}
