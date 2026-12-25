#include "compare_rivals.h"
#include "port/missions.h"
#include "sim/account.h"
#include "sim/employee.h"
#include "sim/medal.h"
#include "sim/missions.h"
#include "sim/player.h"

// Missions and medals (the original's functions from 0x5019d0 to 0x504430).
using namespace pc2;
using namespace pc2::live;
namespace {
using sim::Mission, sim::Missions, sim::Player, sim::Punishment, sim::Reward;
constexpr uint32_t kNone = uint32_t(-1);
constexpr uint32_t kObject = 0x250;

Company& user() { return *sim::game().company(sim::game().own_company()); }
Missions& of_player() { return *sim::game().player(0)->missions(); }

void vary_leaders(Dice& d) {
    for (Company* c : companies()) {
        Player& p = sim::game().player_of(*c);
        for (int i = 0; i < 6; ++i) { p.born_talents()[i] = d.number(0, 1); p.learned_talents()[i] = d.number(0, 2); }
        p.points() = d.one_of({0, 3, 20, 70, 300, 900});
        c->annoyances() = d.one_of({0, 2, 9});
        c->attacks() = d.one_of({0, 1, 20});
        c->other_crimes() = d.one_of({0, 0, 5});
        const int32_t reputation = d.one_of({20, 55, 75, 95});
        for (int32_t& r : c->reputations()) r = reputation + d.number(-10, 5);
        for (uint8_t& n : c->medal_counts()) n = uint8_t(d.one_in(6) ? d.number(1, 3) : 0);
        c->missions_achieved() = d.number(0, 9);
        const float sales = float(d.one_of({0, 900, 40'000, 700'000}));
        for (sim::Account* a : all<sim::Account>(c->accounts())) for (int i = 0; i < sim::kIncomes; ++i) a->income()[i] = sales * float(d.number(0, 100)) / 7;
    }
    user().money() = d.one_of({-500., 100'000., 100'000.5, 499'999., 500'001., 1'000'000., 5'000'000.});
}
void vary_places(Dice& d) {
    sim::City& city = sim::game().played_city();
    city.police_stations() = d.number(0, 6);
    city.headquarters_level()[sim::game().own_player_company()] = d.number(0, 6);
    for (int i = 0; i < sim::kCompanies; ++i) {
        city.official_favour()[i] = d.number(0, 100);
        city.police_attention()[i] = d.number(0, 100);
        city.mayor_favour()[i] = d.number(0, 100);
    }
    const int32_t character = d.one_of({35, 50, 70, 95});       // of everybody in this game
    for (Restaurant* r : restaurants()) {
        r->stars() = d.number(0, 5);
        r->size() = d.number(0, 2);
        for (sim::Shift* s : all<sim::Shift>(r->staff())) {
            sim::Employee& e = *s->employee;
            for (int32_t* v : {&e.base_skill(), &e.base_speed(), &e.motivation(), &e.base_health()}) *v = std::clamp(character + d.number(-15, 15), 0, 100);
            if (d.one_in(3)) e.profession() = d.one_of({sim::Profession::Cook, sim::Profession::Waiter});
        }
    }
    if (!user().restaurants().count) for (Restaurant* r : restaurants()) user().restaurants().add(r);   // takes over those of the others
    if (d.one_in(3) && user().restaurants().count) {            // twenty restaurants, or no smaller ones
        const bool all_large = d.one_in(2);
        if (d.one_in(2)) while (user().restaurants().count < 20) user().restaurants().add(user().restaurants().find(0));
        for (Restaurant* r : all<Restaurant>(user().restaurants())) if (all_large) r->size() = 2;
    }
    if (d.one_in(4)) user().warehouses().clear();
    if (d.one_in(6)) user().restaurants().clear();
    if (d.one_in(4)) user().headquarters() = nullptr;
    const bool everybody = d.one_in(2);
    for (Person* p : all<Person>(sim::game().people())) p->visits(sim::game().own_player_company()) = everybody || d.one_in(5) ? d.number(1, 4) : 0;
}
void vary_game(uint32_t seed) {
    vary(seed);
    Dice d(seed * 31);
    vary_leaders(d);
    vary_places(d);
    for (int i = 0; i < Missions::kEffects; ++i) {
        of_player().rewards()[i] = d.one_in(4) ? d.number(1, 3) : 0;
        of_player().punishments()[i] = d.one_in(4) ? d.number(1, 3) : 0;
    }
}

// A mission that has been accepted.
void start(Missions& m, Mission mission, int32_t amount, uint32_t reward = 41, uint32_t punishment = 41) {
    m.offered() = m.accepted() = true;
    m.kind() = Missions::Kind::Quality;
    m.level() = 1;
    m.giver() = 4;
    m.mission() = mission;
    m.amount() = amount;
    m.hours_left() = 10;
    m.reward() = Reward(reward);
    m.punishment() = Punishment(punishment);
    m.letter() = 0;
}

struct MissionsSave : Compare, testing::WithParamInterface<const char*> {
    std::vector<guest::addr> objects;               // so that one comparison sees what each of many calls left behind

    void on(const std::function<void(FunctionTest&)>& work) {
        const Installed native([] { port::install_recipes(); port::install_restaurant(); port::install_city(); port::install_rivals_ports(); install_all(port::missions_functions()); });
        ASSERT_NO_FATAL_FAILURE(load(GetParam()));
        // The original counts the warehouses of each supplier in variables that it never sets to 0: what it answers depends on what its caller did before.
        // So its copy gets the answer of the native function, which begins at 0.
        replace(0x4e2a20, [](guest::Call& c) { c.r.eax = uint32_t(guest::ref<Company>(c.r.ecx).usual_supplier()); }, 0);
        on_guest([&] {
            port::map_ports();
            for (int i = 0; i < 100; ++i) {
                const guest::addr at = guest::alloc(kObject);
                std::memset(guest::ptr(at), 0xcd, kObject);
                guest::thiscall(0x501aa0, at, {0});
                objects.push_back(at);
            }
            FunctionTest test(native, port::missions_functions());
            work(test);
        });
    }
    Missions& object(size_t i) { return guest::ref<Missions>(objects.at(i)); }
    static void compare(FunctionTest& test, const std::vector<Step>& steps, const std::function<void()>& prepare, bool effect = true) {
        CompareOptions options = with_native_neighbours();
        options.timeout_ms = 10'000;
        test.compare(steps, prepare, options);
        if (effect) { EXPECT_TRUE(has_effect(steps, prepare)) << test.describe(steps[0]); }
    }
};
INSTANTIATE_TEST_SUITE_P(Saves, MissionsSave, testing::Values("third-quarter.piz", "campaign-london.piz", "day-one-noon.piz"),
                         [](const auto& i) { std::string s = i.param; s.resize(s.size() - 4); for (char& c : s) if (c == '-') c = '_'; return s; });
} // namespace

TEST_P(MissionsSave, Judgements) {
    on([&](FunctionTest& test) {
        std::vector<Step> steps;
        for (const guest::addr f : {0x501df0u, 0x501e40u, 0x501ea0u, 0x501f00u, 0x501f90u, 0x502030u, 0x502120u, 0x502180u, 0x5021d0u, 0x502220u, 0x5022d0u, 0x502360u, 0x5023b0u}) steps.push_back({f, objects[0], {}});
        for (uint32_t giver = 0; giver < Missions::kGivers; ++giver) steps.push_back({0x502430, objects[0], {giver}});
        for (const uint32_t percent : {10u, 40u, 50u, 80u, 95u}) for (const guest::addr f : {0x502810u, 0x502890u, 0x502910u, 0x502990u, 0x502a10u}) steps.push_back({f, objects[0], {percent}, Result::Byte});
        for (size_t i = 1; i < 4; ++i) steps.push_back({0x502eb0, objects[i], {}, Result::Byte});
        for (uint32_t seed = 1; seed <= 25; ++seed)
            steps[0].name = std::format("seed {} ", seed), compare(test, steps, [&, seed] { vary_game(seed); object(1).mission() = object(3).mission() = Mission::EveryGuest; }, seed == 1);
        test.expect_different_answers();
    });
}

TEST_P(MissionsSave, Choices) {
    on([&](FunctionTest& test) {
        for (uint32_t seed = 1; seed <= 20; ++seed) {
            std::vector<Step> steps;
            std::vector<std::pair<int32_t, int32_t>> states;    // kind and level, by object
            const auto ask = [&](guest::addr f, int32_t kind, int32_t level, std::vector<uint32_t> args = {}) {
                steps.push_back({f, objects[states.size()], std::move(args)});
                states.emplace_back(kind, level);
            };
            for (int32_t level = 0; level < 4; ++level) {
                for (const guest::addr f : {0x5024f0u, 0x502610u, 0x502a90u}) ask(f, 0, level);
                for (int32_t kind = 0; kind < 7; ++kind) {
                    ask(0x502b80, kind, level);
                    ask(0x502c50, kind, level, {uint32_t(kind)});
                    ask(0x502cb0, kind, level, {uint32_t(kind)});
                }
            }
            compare(test, steps, [&, seed] {
                vary_game(seed);
                for (size_t i = 0; i < states.size(); ++i) { object(i).kind() = Missions::Kind(states[i].first); object(i).level() = states[i].second; }
            }, seed == 1);
        }
        test.expect_different_answers();
    });
}

TEST_P(MissionsSave, Offers) {
    on([&](FunctionTest& test) {
        Dice d(5);
        for (uint32_t seed = 1; seed <= 20; ++seed) {
            std::vector<Step> steps;
            for (size_t i = 0; i < objects.size(); ++i) {       // all by chance, as the game asks; then all givers and levels, and all arguments
                std::vector<uint32_t> args{kNone, kNone, kNone, kNone, kNone, kNone, kNone};
                if (i >= 20) { args[0] = uint32_t(i % 13); args[1] = uint32_t(i / 13 % 5) - 1; }
                if (i >= 85) args = {uint32_t(d.number(-1, 12)), uint32_t(d.number(0, 3)), uint32_t(d.number(-1, 35)), uint32_t(d.one_of({-1, 10})), uint32_t(d.one_of({-1, 7})), uint32_t(d.one_of({-1, 9})), uint32_t(d.one_of({-1, 9}))};
                steps.push_back({0x502ce0, objects[i], args, Result::Nothing});
            }
            const auto prepare = [&, seed] {
                vary_game(seed);
                for (size_t i = 0; i < 20; ++i) for (int g = 0; g < Missions::kGivers; ++g) object(i).had_giver()[g] = i == 0 || (int32_t(seed) + g * 7) % 20 > int32_t(i);  // 0: everybody came
            };
            compare(test, steps, prepare, seed == 1);
        }
    });
}

// Every kind of mission from the moment it is accepted: things that do not count, things that do, success and failure.
TEST_P(MissionsSave, Progress) {
    on([&](FunctionTest& test) {
        for (int32_t m = 0; m < sim::kMissions; ++m) {
            const auto mission = uint32_t(m), other = uint32_t((m + 1) % sim::kMissions);
            std::vector<Step> steps;
            const auto play = [&](size_t i, std::initializer_list<std::pair<guest::addr, std::vector<uint32_t>>> calls) {
                for (const auto& [f, args] : calls) steps.push_back({f, objects[i], args, Result::Nothing});
            };
            constexpr guest::addr kCheck = 0x502f10, kLimit = 0x503180, kNote = 0x503250;
            play(0, {{kNote, {mission, 7}}, {kNote, {mission, 8}}, {kCheck, {mission, 8, kNone}}});                             // amount 0
            play(1, {{kNote, {other, 7}}, {kCheck, {other, 7, kNone}}, {kCheck, {mission, 7, kNone}}});                         // something else
            play(2, {{kNote, {mission, 7}}, {kCheck, {mission, 9, kNone}}});                                                    // another item
            play(3, {{kNote, {mission, kNone}}, {kCheck, {mission, kNone, kNone}}, {kCheck, {kNone, kNone, kNone}}});           // amount 3
            play(4, {{kNote, {mission, 1}}, {kCheck, {mission, kNone, kNone}}, {kNote, {mission, 2}}, {kNote, {mission, 3}}, {kCheck, {mission, 2, kNone}}});
            play(5, {{kNote, {mission, 1}}, {kNote, {mission, 2}}, {kNote, {mission, 3}}, {kNote, {mission, 4}}, {kCheck, {mission, kNone, kNone}}});
            play(6, {{kCheck, {kNone, kNone, 0}}});                                                                             // at once
            play(7, {{kNote, {mission, 1}}, {kCheck, {mission, 1, 0}}});                                                        // not accepted
            play(8, {{kNote, {mission, 1}}, {kNote, {mission, 1}}, {kLimit, {other, 1}}, {kLimit, {mission, 2}}, {kLimit, {mission, 1}}});
            play(9, {{kLimit, {mission, 0}}});
            for (const uint32_t seed : {1u, 2u}) compare(test, steps, [&, seed] {
                vary_game(seed);
                for (size_t i = 0; i < 10; ++i) start(object(i), Mission(m), i < 3 || i > 5 ? 0 : 3, 41 + uint32_t(i % 3), 42);
                object(7).accepted() = false;
                object(8).letter() = sim::game().field<sim::List>(0x308).count ? sim::List::kFirstId : 0;
            });
        }
    });
}

// The player's own mission, also while the reward is money and the mission is to earn some.
TEST_P(MissionsSave, Effects) {
    on([&](FunctionTest& test) {
        for (uint32_t effect = 0; effect < Missions::kEffects; ++effect) for (const uint32_t seed : {1u, 2u, 3u}) {
            const uint32_t number = effect ? effect : kNone;
            const std::vector<Step> reward{{0x5032c0, at(&of_player()), {}, Result::Nothing, std::format("reward {} ", number)}};
            const std::vector<Step> punishment{{0x503b20, at(&of_player()), {}, Result::Nothing, std::format("punishment {} ", number)}};
            const auto prepare = [&] { vary_game(seed); start(of_player(), seed == 2 ? Mission::EarnMoney : Mission::Deliveries, 20'000, number, number); if (seed == 3) of_player().rewards()[35] = of_player().punishments()[35] = 0; };
            compare(test, reward, prepare);
            compare(test, punishment, prepare);
        }
    });
}

TEST_P(MissionsSave, Hours) {
    on([&](FunctionTest& test) {
        for (uint32_t seed = 1; seed <= 6; ++seed) for (const uint32_t hour : {3u, 4u}) {
            std::vector<Step> steps;
            for (size_t i = 0; i < size_t(sim::kMissions); ++i) steps.push_back({0x504430, objects[i], {hour}, Result::Nothing});
            for (uint32_t i = 0; i < 6; ++i) steps.push_back({0x5043f0, objects[40], {20 + i, i % 2}, Result::Nothing});
            compare(test, steps, [&] {
                vary_game(seed);
                for (size_t i = 0; i < size_t(sim::kMissions); ++i) {
                    start(object(i), Mission(i), 0, 21, 21);
                    object(i).accepted() = seed != 2;
                    object(i).counted().add(5u);
                }
                for (int i = 0; i < Missions::kEffects; ++i) for (const size_t o : {0uz, 40uz}) { object(o).rewards()[i] = i % 3; object(o).punishments()[i] = i % 4 - 1; }
            });
        }
        // The hour of the player offers missions, counts their hours and ends them.
        for (uint32_t seed = 1; seed <= 6; ++seed) for (const int state : {0, 1, 2, 3, 4}) for (const Mission m : {Mission::Deliveries, Mission::LoseNoGuests, Mission::GoodRestaurant}) {
            const std::vector<Step> steps{{0x50efe0, at(sim::game().player(0).get()), {seed}, Result::Nothing, std::format("seed {} state {} mission {} ", seed, state, int(m))}};
            compare(test, steps, [&] {
                vary_game(seed);
                Missions& p = of_player();
                guest::ref<uint8_t>(0x57bb3e) = 1;             // missions are switched on
                p.forget();
                if (state >= 2) start(p, m, seed % 2 ? 1 : 0, 41, 42);
                if (state == 3) p.accepted() = false;
                p.hours_left() = state == 4 ? 5 : 0;
                p.hours_to_offer() = state == 1 ? 3 : 0;
                if (seed > 3) p.note(m, 77);
                sim::Object& goals = *guest::ptr<sim::Object>(guest::to_guest(sim::game().player(0)->tasks().get()));
                goals.field<uint8_t>(0xcc) = 0;
                goals.field<int32_t>(0xd0) = 1;
            });
        }
    });
}

TEST_P(MissionsSave, SavedAndCreated) {
    on([&](FunctionTest& test) {
        static guest::addr copy;                    // what is written ends up in game memory, too, so that it is compared
        copy = guest::alloc(0x1000);
        replace(Stream::kWrite, [](guest::Call& c) {
            const size_t at = Stream::bytes.size();
            Stream::write(c);
            std::memcpy(guest::ptr<uint8_t>(copy) + at, &Stream::bytes[at], c.args[1]);
        }, 8);
        replace(Stream::kRead, Stream::read, 8);
        const guest::addr missions = guest::alloc(kObject), medal = guest::alloc(16), stream = 1;
        const guest::addr old_medal = guest::alloc(16), more = guest::alloc(kObject);
        const guest::addr doomed = guest::alloc(kObject), doomed_medal = guest::alloc(16);
        const std::vector<Step> write{{0x501cb0, objects[0], {stream}, Result::Nothing}, {0x501a40, old_medal, {stream}, Result::Nothing}};
        const std::vector<Step> read{{0x501aa0, missions, {stream}}, {0x5019d0, medal, {stream}}, {0x501aa0, more, {0}},
            {0x501b80, objects[1], {stream}, Result::Nothing}, {0x501a70, old_medal, {stream}, Result::Nothing},
            {0x503280, objects[2], {}, Result::Nothing}, {0x501b70, objects[3], {}, Result::Nothing}, {0x501a30, old_medal, {}, Result::Nothing},
            {0x501b50, objects[4], {0}}, {0x501b50, doomed, {1}}, {0x501a10, medal, {0}}, {0x501a10, doomed_medal, {1}}};
        for (uint32_t seed = 1; seed <= 3; ++seed) {
            const auto prepare = [&] {
                Dice d(seed);
                Stream::bytes.clear();
                Stream::read_at = 0;
                for (guest::addr a = objects[0] + 4; a < objects[0] + 0x68; ++a) guest::ref<uint8_t>(a) = uint8_t(d.number(1, 255));
                for (guest::addr a = objects[0] + 0x84; a < objects[0] + kObject; ++a) guest::ref<uint8_t>(a) = uint8_t(d.number(1, 255));
                for (uint32_t i = 0; i < seed * 2 - 2; ++i) for (const size_t o : {0uz, 2uz, 3uz, 4uz}) object(o).counted().add(100 + i);
                for (guest::addr a : {medal, old_medal, doomed_medal}) std::memset(guest::ptr(a), 0x5a, 16);
                std::memset(guest::ptr(missions), 0xab, kObject);
                std::memset(guest::ptr(more), 0xab, kObject);
                guest::thiscall(0x501aa0, doomed, {0});
                sim::game().clock().year = uint16_t(1990 + seed);
            };
            compare(test, write, prepare);
            compare(test, read, [&] { prepare(); for (int i = 0; i < 2; ++i) for (const Step& s : write) { uint32_t none[2]; FunctionTest::run(s, none); } });
        }
    });
}
