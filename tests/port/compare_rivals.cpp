#include "compare_rivals.h"
#include <cstdlib>
#include "port/recipes.h"
#include "sim/ad_campaign.h"
#include "sim/ad_campaign.h"
#include "sim/furnishing.h"

using namespace pc2;
using namespace pc2::live;
namespace {
using sim::Building, sim::BuildingType, sim::City, sim::List, sim::Plan;
constexpr uint32_t kNone = uint32_t(-1);
struct Case { guest::addr function; std::vector<uint32_t> args; Result result = Result::Whole; };
struct Cases {
    std::vector<Case> list;
    using Functions = std::initializer_list<guest::addr>;
    void ask(guest::addr f, std::vector<uint32_t> args, Result r = Result::Whole) { list.push_back({f, std::move(args), r}); }
    void for_players(Functions fs, Result r = Result::Whole) { for (const guest::addr f : fs) for (const uint32_t p : players()) ask(f, {p}, r); }
    void for_restaurants(Functions fs, Result r = Result::Whole) { for (const guest::addr f : fs) for (Restaurant* p : restaurants()) ask(f, {at(p)}, r); }
};
// Everybody else's restaurants, for every company.
template <class Visit> void for_victims(Visit visit) {
    for (Company* c : companies()) for (Restaurant* r : restaurants()) if (r->company() != c->number()) visit(c, r);
}
std::vector<Building*> buildings(BuildingType type) {
    std::vector<Building*> out;
    for (Building* b : all<Building>(sim::game().played_city().buildings())) if (b->type() == type) out.push_back(b);
    return out;
}

struct RivalsSave : RivalsCompare, testing::WithParamInterface<const char*> {
    // Every function once for every case, each time in another state of the game. PC2_ONLY=4f8240 looks at one function.
    static void each(FunctionTest& test, const Cases& cases, uint32_t seeds, const std::function<void()>& prepare = {}, const std::set<guest::addr>& without_effect = {}) {
        const char* const only = std::getenv("PC2_ONLY");
        constexpr uint32_t kMostSeeds = 40;         // until a function has an effect
        uint32_t seed = 0, count = 0;
        std::set<guest::addr> with_effect, functions;
        for (const Case& c : cases.list) for (uint32_t i = 0; i < seeds || (i < kMostSeeds && !with_effect.contains(c.function) && !without_effect.contains(c.function)); ++i) {
            ++seed;
            if (only && std::strtoul(only, nullptr, 16) != c.function) break;
            const std::vector<Step> steps{{c.function, at(&rivals()), c.args, c.result, std::format("seed {} ", seed)}};
            const auto prepared = [&, seed] { vary(seed); if (prepare) prepare(); };
            test.compare(steps, prepared, with_native_neighbours());
            functions.insert(c.function);
            if (!with_effect.contains(c.function) && has_effect(steps, prepared)) with_effect.insert(c.function);
            ++count;
        }
        std::cout << count << " comparisons of " << functions.size() << " functions\n";
        EXPECT_GT(count, 0u);
        // A native function that does nothing must not pass.
        for (const guest::addr f : functions) if (!without_effect.contains(f)) { EXPECT_TRUE(with_effect.contains(f)) << std::hex << f; }
    }
};
INSTANTIATE_TEST_SUITE_P(Saves, RivalsSave, testing::Values("third-quarter.piz", "campaign-london.piz", "day-one-noon.piz"),
                         [](const auto& i) { std::string s = i.param; s.resize(s.size() - 4); for (char& c : s) if (c == '-') c = '_'; return s; });
} // namespace

// Answers, and small changes in the players' own memory.
TEST_P(RivalsSave, Questions) {
    on(GetParam(), [](FunctionTest& test) {
        Cases c;
        const guest::addr memory = guest::alloc(0x10000);
        std::memset(guest::ptr(memory), 0xee, 0x10000);
        City& city = sim::game().played_city();
        for (Company* company : companies()) {
            const uint32_t number = uint32_t(company->number());
            c.ask(0x4f7a50, {number});
            for (const uint32_t price : {500u, 30'000u, 200'000u}) c.ask(0x4ff650, {at(company), price});
            for (const uint32_t with_station : {0u, 1u}) c.ask(0x4f88c0, {number, at(&city), with_station});
            c.ask(0x4f89d0, {number, at(&city)});
            c.ask(0x4fcc00, {number}, Result::Nothing);
            for (const uint32_t change : {7u, 200u, uint32_t(-30)}) c.ask(0x4ffeb0, {number, change}, Result::Nothing);
        }
        c.for_restaurants({0x4f7320}, Result::Nothing);
        for (Restaurant* r : restaurants()) {
            c.ask(0x4f7a00, {at(r), memory}, Result::Nothing);
            for (const uint32_t most : {1u, 4u}) c.ask(0x4f7b90, {at(r), memory, memory + 4, most});
            c.ask(0x4fbae0, {at(r->map().get()), memory}, Result::Nothing);
            c.ask(0x4fba90, {at(r->map().get()), 3, 5, memory, memory + 4}, Result::Nothing);
        }
        c.for_players({0x501980, 0x4ffa60, 0x4f7920});
        for (const uint32_t p : players()) {
            const List& own = rivals().rival(int32_t(p)).company()->restaurants();
            const uint32_t first = own.count ? uint32_t(own.at<Restaurant>(0)->number()) : 0;
            for (const uint32_t for_sale : {0u, 1u}) c.ask(0x4f8240, {p, at(&city), for_sale, memory});
            c.ask(0x4f8510, {p, at(&city)});
            for (int i = 0; i < 4; ++i) c.ask(0x4fdbe0, {p, 0});
            for (const uint32_t position : {0u, 1u, 50u}) for (const uint32_t only_open : {0u, 1u}) c.ask(0x500e80, {p, position, only_open});
            for (const uint32_t change : {11u, 150u, uint32_t(-45)}) c.ask(0x4fcc30, {p, change}, Result::Nothing);
            c.ask(0x4ffa90, {p, 9}, Result::Nothing);
            for (const uint32_t plan : {5u, 7u, 8u, 9u, 10u, 16u}) for (const uint32_t restaurant : {kNone, first}) {
                c.ask(0x500f40, {p, plan, restaurant, 3}, Result::Nothing);
                c.ask(0x501040, {p, plan, restaurant}, Result::Nothing);
            }
            for (const uint32_t position : {0u, 4u, 9u}) c.ask(0x500fd0, {p, position}, Result::Nothing);
        }
        for (int i = 0; i < 3; ++i) c.ask(0x4f8710, {at(&city)});
        for (const guest::addr f : {0x4f6e70u, 0x500030u}) c.ask(f, {}, Result::Nothing);
        for (const uint32_t aside : {0u, 1u}) c.ask(0x4fc7a0, {aside}, Result::Nothing);
        each(test, c, 3, {}, {0x4f7920});            // that one really does nothing
        Cases without_plans;                        // who has a plan already keeps it
        without_plans.for_players({0x500ec0}, Result::Nothing);
        each(test, without_plans, 8, [] { for (const uint32_t p : players()) rivals().rival(int32_t(p)).forget_intentions(); });
        Cases with_wrong_fields;
        for (const guest::addr f : {0x4f6fb0u, 0x4f7080u}) with_wrong_fields.ask(f, {}, Result::Nothing);
        each(test, with_wrong_fields, 1, [] {
            rivals().pause_wanted() = 1;
            for (const uint32_t p : players()) { sim::Rival& r = rivals().rival(int32_t(p)); r.player() = nullptr; r.company() = nullptr; r.company_number() = 77; }
        });
    });
}
// The worst of many restaurants is never given up, however many there are: the original compares the wrong number.
TEST_P(RivalsSave, ManyRestaurants) {
    on(GetParam(), [](FunctionTest& test) {
        Cases c;
        c.for_players({0x4f7920});
        each(test, c, 3, [] {
            for (const uint32_t p : players()) {
                List& own = rivals().rival(int32_t(p)).company()->restaurants();
                const std::vector<Restaurant*> once = all<Restaurant>(own);
                while (!once.empty() && own.count < 25) for (Restaurant* r : once) own.add(r);
            }
        }, {0x4f7920});
    });
}
TEST_P(RivalsSave, ChoicesOfPlans) {
    on(GetParam(), [](FunctionTest& test) {
        Cases c;
        const guest::addr memory = guest::alloc(sizeof(sim::Intention) * 64);
        uint32_t used = 0;
        const auto intention = [&](uint32_t player, Plan plan, int32_t restaurant) {
            const guest::addr a = memory + 16 * used++ % (16 * 64);
            guest::ref<sim::Intention>(a) = {restaurant, 0, uint16_t(player), 5, plan};
            return a;
        };
        for (const uint32_t p : players()) {
            for (const Plan plan : {Plan::Anything, Plan::Branches, Plan::ImproveRestaurant, Plan::Syndicate, Plan::Surroundings, Plan::Annoy}) c.ask(0x5010b0, {intention(p, plan, -1)});
            Company& company = *rivals().rival(int32_t(p)).company();
            for (uint32_t plan = 0; plan < 25; ++plan) c.ask(0x5012d0, {plan, intention(p, Plan(plan), company.restaurants().count ? 0 : -1)}, Result::Nothing);
        }
        each(test, c, 2);
    });
}
// What the players do with their own company.
TEST_P(RivalsSave, Business) {
    on(GetParam(), [](FunctionTest& test) {
        Cases c;
        c.for_players({0x4f8bf0, 0x4fc290, 0x4fc3b0, 0x4fc470, 0x4fc5f0, 0x4fe570, 0x4fc630, 0x4fd190});
        c.for_players({0x4fe870}, Result::Nothing);
        c.for_restaurants({0x4ff6e0});
        for (int i = 0; i < 4; ++i) c.ask(0x4fc560, {}, Result::Nothing);
        for (Restaurant* r : restaurants()) {
            const uint32_t player = uint32_t(sim::game().company(r->company())->player());
            for (const guest::addr reports : {0u, at(r->reports())}) c.ask(0x4fccb0, {at(r), reports}, Result::Nothing);
            c.ask(0x4fc0f0, {player, at(r)});
            c.ask(0x4fd310, {player, at(r)});
        }
        const auto walls = buildings(BuildingType::Poster);
        for (const uint32_t p : players()) {
            for (sim::AdCampaign* a : all<sim::AdCampaign>(rivals().rival(int32_t(p)).company()->campaigns())) c.ask(0x4fe5f0, {p, at(a)});
            for (size_t i = p; i < walls.size(); i += 9) c.ask(0x5001f0, {p, at(walls[i]), 0});
        }
        for (Company* company : companies()) for (const guest::addr f : {0x4ff9e0u, 0x5003e0u}) c.ask(f, {at(company)}, Result::Nothing);
        each(test, c, 4);
        // Vermin everywhere, and posters nearby.
        Cases surroundings;
        surroundings.for_players({0x4fd520, 0x500070}, Result::Nothing);
        each(test, surroundings, 4, [] {
            sim::Game& g = sim::game();
            int32_t next = 0;
            for (Restaurant* r : restaurants()) {
                const int32_t position = 3 * next++;
                int32_t id = 0;
                if (auto* const p = sim::from_address<Person>(g.people().find(position, &id))) { p->role() = sim::Role::Rat; r->building()->visitors().add(uint32_t(id)); }
                r->count_rivals();
                for (sim::NearbyWall* b : all<sim::NearbyWall>(*r->rivals())) b->distance /= 8;
            }
            Building* const house = buildings(BuildingType::Residence)[0];
            for (Company* c : companies()) if (!c->headquarters()) c->headquarters() = house;
            for (int32_t& level : std::span(g.played_city().headquarters_level(), sim::kCompanies)) level = 5;
        });
    });
}
TEST_P(RivalsSave, Places) {
    on(GetParam(), [](FunctionTest& test) {
        Cases c;
        c.for_players({0x4fce20, 0x4ffad0});
        for (const uint32_t p : players()) if (rivals().rival(int32_t(p)).company()->restaurants().count) c.ask(0x4f7ed0, {p});   // see FirstRestaurant
        sim::Game& g = sim::game();
        City& city = g.played_city();
        const uint32_t city_number = uint32_t(g.current_city());
        const auto empty = buildings(BuildingType::EmptyRestaurant), stores = buildings(BuildingType::EmptyWarehouse), houses = buildings(BuildingType::Residence);
        const auto some = [&](const std::vector<Building*>& from, uint32_t i) { return at(from[(i * 37 + 5) % from.size()]); };
        uint32_t n = 0;
        for (const uint32_t p : players()) {
            const uint32_t company = uint32_t(g.company_of(int32_t(p)));
            for (const uint32_t finished : {0u, 1u}) {
                if (!empty.empty()) c.ask(0x4f7420, {city_number, some(empty, n), p, n % 3, finished});
                c.ask(0x4f7420, {city_number, some(houses, n), p, 0, finished});
                if (!stores.empty()) c.ask(0x4f7710, {city_number, some(stores, n), company, n % 3, finished});
                c.ask(0x4fd0f0, {company, at(&city), some(houses, n + 1), n % 6, finished}, Result::Nothing);
                c.ask(0x4f8a80, {p, finished ? kNone : 1, finished, n % 4});
                ++n;
            }
            c.ask(0x4fd0a0, {at(g.company(int32_t(company)).get()), at(&city), 2}, Result::Nothing);
        }
        for (const uint32_t count : {0u, 1u, 4u}) c.ask(0x4ffbe0, {count}, Result::Nothing);
        for (Restaurant* r : restaurants()) {
            for (const guest::addr reports : {0u, at(r->reports())}) c.ask(0x4fc7d0, {at(r), reports});
            for (const uint32_t at_once : {0u, 1u}) c.ask(0x4fc990, {at(r), at_once}, Result::Nothing);
            for (const uint32_t change : {5u, 6u}) c.ask(0x4f78e0, {at(r), change}, Result::Nothing);
        }
        for (Company* company : companies()) c.ask(0x4fca30, {at(company)}, Result::Nothing);
        each(test, c, 3);
        Cases full_kitchens;
        full_kitchens.for_restaurants({0x4ffe00}, Result::Nothing);
        each(test, full_kitchens, 3, [] {
            for (Restaurant* r : restaurants()) for (sim::Shift* s : all<sim::Shift>(r->staff())) { s->employee->profession() = sim::Profession::Cook; s->slot = 3; }
        });
    });
}
TEST_P(RivalsSave, Rooms) {
    on(GetParam(), [](FunctionTest& test) {
        Cases c;
        uint32_t n = 0;
        for (Restaurant* r : restaurants()) {
            const uint32_t player = uint32_t(sim::game().company(r->company())->player());
            for (uint32_t style = 0; style < 5; ++style, ++n) c.ask(0x4fb660, {player, at(r), style, n % 3, (n / 2) % 3, n % 3 - 1});
            c.ask(0x4fb660, {player, at(r), kNone, kNone, kNone, kNone});
            for (const uint32_t count : {1u, 3u}) c.ask(0x4ffcb0, {at(r), count}, Result::Byte);
        }
        each(test, c, 3, [] {
            for (Restaurant* r : restaurants()) {       // furnishing waits for guests and for other work
                r->building()->visitors().count = r->building()->visitors().live = 0;
                r->building()->hours_of_work() = r->pending_change() = 0;
            }
        });
    });
}
TEST_P(RivalsSave, Staff) {
    on(GetParam(), [](FunctionTest& test) {
        Cases c;
        const guest::addr memory = guest::alloc(0x100);
        c.for_players({0x4fe040});
        for (Company* company : companies()) if (company->headquarters()) c.ask(0x4f7e80, {at(company)});
        c.for_restaurants({0x4f7b50, 0x4fe420}, Result::Nothing);
        c.for_restaurants({0x4f7c30});
        for (Restaurant* r : restaurants()) {
            Company* const company = sim::game().company(r->company()).get();
            c.ask(0x4f8d40, {at(r), at(r->reports())});
            for (uint32_t profession = 0; profession < 4; ++profession) {
                c.ask(0x4f7cb0, {at(r), memory, profession}, Result::Nothing);
                c.ask(0x4f7dd0, {at(r), profession});
            }
            c.ask(0x4febb0, {uint32_t(company->player()), at(r)});
            if (company->headquarters()) for (const guest::addr f : {0x4fe300u, 0x4fe370u}) c.ask(f, {at(company), at(r)});
            for (sim::Shift* s : all<sim::Shift>(r->staff())) c.ask(0x4ffef0, {at(r), at(&*s->employee->person())}, Result::Nothing);
        }
        each(test, c, 3);
    });
}
TEST_P(RivalsSave, Crime) {
    on(GetParam(), [](FunctionTest& test) {
        Cases c;
        c.for_players({0x4fd610, 0x4fecc0, 0x4ff8b0});
        for (Company* company : companies()) {
            
            for (Company* other : companies()) if (other != company && other->headquarters()) c.ask(0x4ff530, {at(company), at(other->headquarters().get())});
        }
        for_victims([&](Company* company, Restaurant* r) {
            for (const guest::addr f : {0x4fde00u, 0x4fdf00u, 0x4fee30u, 0x4fefb0u, 0x4ff080u, 0x4ff200u, 0x4ff390u, 0x4ff4c0u}) c.ask(f, {at(company), at(r)});
            for (const uint32_t load : {3u, 7u, 9u, 13u}) c.ask(0x4fd9b0, {at(company), at(r), load});
            for (const uint32_t office : {0u, 1u, 2u}) c.ask(0x4fdcf0, {at(company), at(r), office});
            c.ask(0x4fdb20, {at(company), 0, at(r)});
        });
        each(test, c, 2);
        Cases jobs;
        for (Company* company : companies()) for (const uint32_t role : {0x1du, 0x1eu, 0x1fu}) jobs.ask(0x4fea70, {at(company), role});
        each(test, jobs, 3, [] {
            Building* const house = buildings(BuildingType::Residence)[0];
            for (Company* company : companies()) { company->staff().clear(); company->money() += 20'000; if (!company->headquarters()) company->headquarters() = house; }
            for (int32_t& level : std::span(sim::game().played_city().headquarters_level(), sim::kCompanies)) level = 5;
        });
    });
}
// The players think and act for some hours, one after the other.
TEST_P(RivalsSave, Turns) {
    on(GetParam(), [](FunctionTest& test) {
        Cases plans;
        plans.for_players({0x5016c0}, Result::Nothing);
        each(test, plans, 20);
        for (uint32_t seed = 1; seed <= 25; ++seed) {
            std::vector<Step> steps;
            for (int turn = 0; turn < 12; ++turn) for (const uint32_t p : players()) for (const guest::addr f : {0x500ec0u, 0x5016c0u}) steps.push_back({f, at(&rivals()), {p}, Result::Nothing});
            test.compare(steps, [seed] {
                vary(seed);
                for (const uint32_t p : players()) {
                    sim::Rival& r = rivals().rival(int32_t(p));
                    r.sleeps_until() = 0;
                    if (seed % 5 == p) r.company()->restaurants().clear();      // starts anew
                }
            }, with_native_neighbours());
        }
    });
}
// The first restaurant. The original looks at a number that it has not set; only a call from a whole turn leaves there what the game leaves.
TEST_P(RivalsSave, FirstRestaurant) {
    on(GetParam(), [](FunctionTest& test) {
        for (const uint32_t p : players()) for (uint32_t seed = 1; seed <= 6; ++seed) {
            const auto prepare = [&] {
                vary(seed);
                sim::Rival& r = rivals().rival(int32_t(p));
                r.company()->restaurants().clear();
                r.company()->money() = 400'000;
                r.cash() = 400'000;
                r.sleeps_until() = 0;
                r.intentions()[0] = {-1, 0, uint16_t(p), 5, Plan::BuyRestaurant};
            };
            const std::vector<Step> turn{{0x500ec0, at(&rivals()), {p}, Result::Nothing}, {0x5016c0, at(&rivals()), {p}, Result::Nothing}};
            test.compare(turn, prepare, with_native_neighbours());
            EXPECT_TRUE(has_effect(turn, prepare));
        }
    });
}
// The body of the thread, with a clock that stands still. Sleeping ends it after a while, and pauses it in between.
TEST_P(RivalsSave, Thread) {
    on(GetParam(), [](FunctionTest& test) {
        static guest::addr sleeps;                  // how many, and how long each
        sleeps = guest::alloc(4 * 200);
        std::memset(guest::ptr(sleeps), 0, 4 * 200);
        const guest::addr sleep = guest::make_thunk("sleep", [](guest::Call& c) {
            constexpr uint32_t kPause = 15, kGoOn = 19, kStop = 90;
            auto* const log = guest::ptr<uint32_t>(sleeps);
            log[++log[0]] = c.args[0];
            if (log[0] == kPause) rivals().pause_wanted() = 1;
            if (log[0] == kGoOn) rivals().pause_wanted() = 0;
            if (log[0] == kStop) rivals().stop_wanted() = 1;
            sim::game().clock().total_hours += log[0] % 3;
        }, 4);
        for (uint32_t seed = 1; seed <= 8; ++seed) {
            const auto prepare = [&] {
                vary(seed);
                for (const uint32_t p : players()) rivals().rival(int32_t(p)).sleeps_until() = 0;
                rivals().pause_wanted() = rivals().stop_wanted() = 0;
                guest::ref<guest::addr>(0x55c08c) = sleep;
                // Between turns native players wait in game time. Here that time is the original's, and their waits are recorded like its own.
                port::game_ms = [] { return guest::call(guest::ref<guest::addr>(0x55c294)); };
                port::wait_game_ms = [](uint32_t, uint32_t ms) { guest::call(guest::ref<guest::addr>(0x55c08c), {ms}); };
            };
            const std::vector<Step> run{{0x4f7090, at(&rivals()), {}, Result::Nothing}};
            test.compare(run, prepare, with_native_neighbours());
            EXPECT_TRUE(has_effect(run, prepare));
        }
        // Waiting for the thread: it does not answer, or it is at rest already.
        for (const int32_t paused : {0, 1}) for (const int32_t thinking : {0, 1}) test.compare({{0x4f7020, at(&rivals()), {}, Result::Nothing}}, [&] {
            guest::ref<guest::addr>(0x55c08c) = sleep;
            rivals().is_paused() = paused;
            rivals().is_thinking() = thinking;
        });
    });
}
