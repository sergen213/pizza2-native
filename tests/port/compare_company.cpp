#include "port/company.h"
#include "port/port.h"
#include "company_objects.h"

using namespace pc2;
using namespace pc2::live;
namespace {
// Everything that only answers a question about companies.
std::vector<Step> questions() {
    std::vector<Step> s;
    const auto ask = [&](guest::addr f, const void* self, std::vector<uint32_t> args, Result r = Result::Whole) { s.push_back({f, at(self), std::move(args), r}); };
    sim::Game& game = sim::game();
    const uint32_t now = uint32_t(game.quarter()), year = game.clock().year;
    const auto flags = guest::alloc(8);
    std::memcpy(guest::ptr(flags), "\1\0\1\0\0\1\0\0", 8);
    for (Company* c : companies()) {
        ask(0x4ddcc0, c, {}); ask(0x4e2250, c, {}); ask(0x4e2280, c, {});
        for (uint32_t q = 0; q <= now + 1; ++q) ask(0x4ddce0, c, {q});
        ask(0x4ddde0, c, {});
        const auto recipes = all<sim::Recipe>(c->recipes());
        for (uint32_t i = 0; i < recipes.size() + 2; ++i) ask(0x4dde30, c, {i});
        const auto places = restaurants_and_none(c);
        for (size_t i = 0; i <= recipes.size(); ++i) {
            sim::Recipe* const r = i < recipes.size() ? recipes[i] : nullptr;
            ask(0x4dde70, c, {at(r)}); ask(0x4ddeb0, c, {at(r)}); ask(0x4e0f40, c, {at(r)}, Result::Byte);
            if (r) { ask(0x4e0f10, c, {at(r)}, Result::Byte); for (const uint32_t g : {kAny, 0u, 1u, 5u, 7u}) ask(0x4ddf10, c, {at(r), g}, Result::Float); }
        }
        for (const guest::addr r : places) for (const guest::addr groups : {0u, flags}) { ask(0x4ddfb0, c, {groups, r}); ask(0x4de030, c, {groups, r}); }
        for (const guest::addr r : places) {
            for (const guest::addr f : {0x4de0d0u, 0x4de120u, 0x4de670u}) ask(f, c, {r});
            for (const guest::addr f : {0x4de300u, 0x4de360u, 0x4de570u}) ask(f, c, {r}, Result::Float);
            for (uint32_t g = 0; g < 8; ++g) for (uint32_t t = 0; t < 9; ++t) { ask(0x4de1a0, c, {g, t, r}); ask(0x4de280, c, {g, t, r}, Result::Float); }
            for (uint32_t q = 0; q <= now; ++q) {
                for (uint32_t g = 0; g < 8; ++g) { ask(0x4de210, c, {g, q, r}); ask(0x4de470, c, {g, q, r}, Result::Float); }
                for (uint32_t k = 0; k < 7; ++k) ask(0x4de4f0, c, {k, q, r}, Result::Float);
            }
            for (uint32_t k = 0; k < 4; ++k) for (uint32_t t = 0; t < 9; ++t) ask(0x4de600, c, {k, t, r});
        }
        for (uint32_t size = 0; size < 4; ++size) ask(0x4de6c0, c, {size});
        ask(0x4de710, c, {});
        for (const uint32_t p : {0u, 1u, 2u, 3u, kAny}) ask(0x4e0830, c, {p});
        for (const uint32_t y : {year - 1, year, kAny}) for (const uint32_t q : {uint32_t(-2), kAny, 0u, now - 1, now}) {
            if (y != kAny) for (const uint32_t n : {0u, 3u, 19u}) ask(0x4e0880, c, {n, y, q});
            for (uint32_t k = kAny; k != 26; ++k) { ask(0x4e09e0, c, {k, y, q}, Result::Float); if (k != 25) ask(0x4e0aa0, c, {k, y, q}, Result::Float); }
            ask(0x4e0df0, c, {y, q}, Result::Float);
        }
        for (uint32_t k = kAny; k != 26; ++k) for (const uint32_t q : {uint32_t(-2), 0u, now - 1, now}) ask(0x4e0920, c, {k, q}, Result::Float);
        for (const uint32_t limit : {0u, 1u, 2u, 5u, 100u}) ask(0x4e0e90, c, {limit});
        for (uint32_t g = kAny; g != 9; ++g) { ask(0x4e3e80, c, {g}); ask(0x4e3f00, c, {g}); }
        for (uint32_t q = kAny; q != now + 1; ++q) { ask(0x4e2c40, c, {q}); ask(0x4e2ca0, c, {q}); }
        ask(0x4e2d00, c, {}); ask(0x4e34e0, c, {}); ask(0x4e3780, c, {}, Result::Float);
        ask(0x4e3610, c, {}); ask(0x4e3820, c, {}); ask(0x4e3890, c, {});
        for (const uint32_t kind : {0x16u, 0x17u, 0x1du, 0x1eu, 0x1fu, 0x20u}) {
            for (const guest::addr f : {0x4e1d40u, 0x4e1db0u, 0x4e1e40u, 0x4e1ee0u, 0x4e1fe0u, 0x4e3730u}) ask(f, c, {kind});
            for (uint32_t t = 0; t < 3; ++t) ask(0x4e25b0, c, {kind, t});
            for (const guest::addr r : places) if (r) { ask(0x4e2750, c, {r, kind}); for (const uint32_t task : {kAny, 1u, 15u, 18u}) ask(0x4e27d0, c, {r, kind, task}); }
        }
        ask(0x4e1d40, c, {kAny}); ask(0x4e1db0, c, {kAny});
        for (sim::Person* p : all<sim::Person>(game.people())) ask(0x4e1f70, c, {at(p)});
        const auto warehouses = all<sim::Warehouse>(c->warehouses());
        for (sim::Warehouse* w : warehouses) { ask(0x4e2330, c, {at(w->building().get())}); ask(0x4e2370, c, {at(w)}); }
        ask(0x4e2330, c, {0x1000}); ask(0x4e2370, c, {0});
        for (Company* other : companies()) for (Restaurant* r : sim::items<Restaurant>(other->restaurants())) {
            for (const uint32_t inside : {0u, 1u}) ask(0x4e2860, c, {at(r), inside});
            ask(0x4e23b0, c, {at(r)}); ask(0x4e34a0, c, {uint32_t(r->number())}); ask(0x4e2e40, c, {at(r->building().get())}, Result::Byte);
            ask(0x4e3510, c, {at(r->building().get())});
        }
        for (Company* other : companies()) ask(0x4e2e40, c, {at(other->headquarters().get())}, Result::Byte);
        const auto houses = all<sim::Building>(game.played_city().buildings());
        for (size_t i = 0; i < houses.size(); i += 7) ask(0x4e3550, c, {at(houses[i])});
        for (sim::Building* b : houses) if (b->type() == sim::BuildingType::Poster) ask(0x4e3510, c, {at(b)});
        for (int i = 0; i < sim::City::kSuppliers; ++i) ask(0x4e2410, c, {at(&game.played_city()), at(game.played_city().suppliers() + i)}, Result::Float);
        ask(0x4e2410, c, {at(&game.played_city()), 0}, Result::Float);
        const auto pair = guest::alloc(8);
        ask(0x4e2a90, c, {pair, pair + 4}, Result::Nothing);
        ask(0x4e2b70, c, {});
    }
    return s;
}
// Totals of the flavours, a variable of the original that nothing else reads.
const CompareOptions kIgnoreFlavourTotals{.ignore = {{0x57dfc0, 28}}};
} // namespace

struct SaveTest : CompanyCompare, testing::WithParamInterface<const char*> {};
INSTANTIATE_TEST_SUITE_P(Saves, SaveTest, testing::Values("third-quarter.piz", "campaign-london.piz", "own-recipe.piz", "staff-and-chair.piz"),
                         [](const auto& i) { std::string s = i.param; s.resize(s.size() - 4); for (char& c : s) if (c == '-') c = '_'; return s; });
TEST_P(SaveTest, Questions) {
    on(GetParam(), [](FunctionTest& test) {
        test.compare(questions(), {}, kIgnoreFlavourTotals);
        // The same questions about companies with staff and with other numbers.
        for (uint32_t seed = 1; seed <= 12; ++seed) test.compare(questions(), [seed] { employ_people(); vary_companies(seed); }, kIgnoreFlavourTotals);
        if (GetParam() == std::string_view("third-quarter.piz")) test.expect_different_answers(); // the others are too young for some answers
    });
}

namespace {
} // namespace

TEST_F(CompanyCompare, Money) {
    on("third-quarter.piz", [](FunctionTest& test) {
        const uint32_t now = uint32_t(sim::game().quarter());
        for (const int32_t busy : {0, 1}) for (const double cash : {5000.0, 0.0, -300.25, 999'999'990.0}) for (Company* c : companies()) {
            const auto prepare = [=] { sim::game().loading() = busy; c->money() = cash; c->hours_in_debt() = 7; };
            std::vector<Step> steps{does(0x4e3be0, c), does(0x4ddcc0, c, {}, Result::Whole)};
            for (const float amount : {0.0f, 1234.56f, 5000.0f, 5000.5f, -77.7f}) for (const uint32_t quarter : {kAny, now - 1, now + 5}) for (const uint32_t yes : {0u, 1u}) {
                steps.push_back(does(0x4e0b60, c, {3 + yes, port::bits(amount), yes, quarter}, Result::Byte));
                steps.push_back(does(0x4e0c40, c, {20 + yes, port::bits(amount), quarter, yes}));
            }
            test.compare(steps, prepare);
        }
        test.compare({does(0x4e0170, sim::game().company_or_none(0)), does(0x4e0b60, sim::game().company_or_none(0), {1, port::bits(1.1f), 0, kAny}, Result::Byte)});
        test.expect_effect({does(0x4e0b60, sim::game().company_or_none(0), {1, port::bits(1.1f), 0, kAny})});
        test.expect_effect({does(0x4e0c40, sim::game().company_or_none(0), {1, port::bits(1.1f), kAny, 1})});
        test.expect_effect({does(0x4e0170, sim::game().company_or_none(0))});
        test.expect_effect({does(0x4e3be0, sim::game().company_or_none(0))}, [] { sim::game().company_or_none(0)->hours_in_debt() = 7; });
    });
}

TEST_P(SaveTest, HourOfACompany) {
    on(GetParam(), [](FunctionTest& test) {
        const uint32_t year = sim::game().clock().year;
        for (uint32_t seed = 1; seed <= 12; ++seed) for (Company* c : companies()) {
            SCOPED_TRACE(std::format("seed {}, company {}", seed, c->number()));
            const auto prepare = [=] {
                busy_companies(seed)();
                std::mt19937 engine(seed);
                sim::host().random_state() = seed * 7919;
                constexpr int32_t kOverdrawn[] = {0, 22, 23, 34, 35, 47};
                if (engine() % 2) { c->money() = -1000.0 * (engine() % 9000); c->hours_in_debt() = kOverdrawn[engine() % 6]; }
                c->automatic() = uint16_t(engine() % 4 * 0x10);
                for (Company* any : companies()) for (sim::AdCampaign* a : sim::items<sim::AdCampaign>(any->campaigns())) {
                    a->running() = engine() % 4 != 0;
                    a->ingredient() = int32_t(engine() % 20);
                    a->daily_cost() = int32_t(engine() % 30'000);
                }
            };
            for (const uint32_t hour : {0u, 7u, 9u}) test.compare({does(0x4e0200, c, {hour, 2, year}), does(0x4e0200, c, {hour + 1, 2, year})}, prepare);
        }
        test.expect_effect({does(0x4e0200, sim::game().company_or_none(0), {3, 2, year})});
    });
}
// Longer without money than the bank allows: the player loses, a computer player gives up.
TEST_F(CompanyCompare, LastHourOfACompany) {
    on("third-quarter.piz", [](FunctionTest& test) {
        for (Company* c : companies()) for (uint32_t seed = 1; seed <= 3; ++seed)
            test.compare({does(0x4e0200, c, {5, 2, 2000})}, [=] { busy_companies(seed)(); c->money() = -5e6; c->hours_in_debt() = 48; });
    });
}

TEST_P(SaveTest, EndOfAQuarter) {
    on(GetParam(), [](FunctionTest& test) {
        for (uint32_t seed = 0; seed <= 8; ++seed) for (const uint32_t year_ends : {0u, 1u}) for (Company* c : companies()) {
            SCOPED_TRACE(std::format("seed {}, year ends {}, company {}", seed, year_ends, c->number()));
            const auto prepare = [=] {
                if (seed) busy_companies(seed)();
                ++sim::game().clock().days;
                sim::game().clock().year = uint16_t(sim::game().clock().year + year_ends);
            };
            test.compare({does(0x4e0170, c), does(0x4de760, c, {year_ends}), does(0x4dec10, c)}, prepare, kRatesMenus);
        }
        Company* const c = sim::game().company_or_none(0);
        test.expect_effect({does(0x4dec10, c)});
        test.expect_effect({does(0x4de760, c, {0})});
    });
}

TEST_P(SaveTest, Actions) {
    on(GetParam(), [](FunctionTest& test) {
        const GameStandsStill from_choice_to_comparison;            // the people chosen here must not leave the city meanwhile
        sim::Game& game = sim::game();
        const auto more_recipes = [] { // the first ones once more, for the lists of all lengths; some on the menu, with sales
            for (Company* c : companies()) for (int32_t i = c->recipes().count; i-- > 0;) {
                auto* const r = c->recipes().at<sim::Recipe>(i);
                r->recently_sold() = i * i % 37;
                r->on_menu() = i % 3 != 0;
            }
        };
        const auto text = guest::alloc(1000), counts = guest::alloc(64);
        std::strcpy(guest::ptr<char>(text), "Now: ");
        std::vector<Step> steps;
        const auto prepare = [&] { busy_companies(3)(); more_recipes(); };
        const auto persons = all<sim::Person>(game.people());
        const auto houses = all<sim::Building>(game.played_city().buildings());
        for (Company* c : companies()) {
            for (const guest::addr f : {0x4ddd20u, 0x4e1b80u, 0x4e28e0u, 0x4e2950u, 0x4e29b0u, 0x4e3b70u, 0x4e3c00u, 0x4e3f50u}) steps.push_back(does(f, c));
            steps.push_back(does(0x4e1bc0, c, {}, Result::Whole));
            steps.push_back(does(0x4e3660, c, {}, Result::Byte));
            for (sim::Recipe* r : all<sim::Recipe>(c->recipes())) for (const uint32_t yes : {0u, 1u}) steps.push_back(does(0x4e3460, c, {at(r), yes}));
            for (sim::Recipe* r : all<sim::Recipe>(c->recipes())) steps.push_back(does(0x4ddd60, c, {at(r)}));
            steps.push_back(does(0x4e3460, c, {0, 1}));
            for (int32_t i = 0; i < 40 && i < game.people().count; ++i) {
                int32_t id = 0;
                game.people().find(i, &id);
                if (!can_walk(persons[size_t(i)])) continue;
                steps.push_back(does(0x4e2110, c, {uint32_t(id)}));
                steps.push_back(does(0x4e21d0, c, {uint32_t(id)}));
                steps.push_back(does(0x4e2dc0, c, {at(persons[size_t(i)])}));
            }
            steps.push_back(does(0x4e2110, c, {999'999}));
            steps.push_back(does(0x4e21d0, c, {999'999}));
            for (Company* other : companies()) {
                const uint32_t n = uint32_t(other->number());
                for (const uint32_t place : {0u, 1u, 19u, 20u, 39u, 40u}) steps.push_back(does(0x4e33a0, c, {at(other), place, counts, text}, Result::Byte));
                steps.push_back(does(0x4e3dd0, c, {n}));
                for (const uint32_t by : {0u, 1u}) for (const uint32_t staff : {0u, 1u}) steps.push_back(does(0x4e3d80, c, {n, by, staff}));
                for (const uint32_t home : {0u, 1u}) steps.push_back({0x4e3df0, 0, {n, home}, Result::Nothing});
                for (Restaurant* r : all<Restaurant>(other->restaurants())) {
                    steps.push_back(does(0x4e2f30, c, {at(r->building().get()), counts, text}));
                    for (int32_t i = 0; i < 40 && i < game.people().count; i += 13) {
                        if (!can_walk(persons[size_t(i)])) continue;
                        const auto employee = guest::alloc(8);
                        game.people().find(i, guest::ptr<int32_t>(employee));
                        steps.push_back(does(0x4e3d30, c, {at(r), 1234, employee}));
                    }
                }
            }
            for (sim::Warehouse* w : all<sim::Warehouse>(c->warehouses())) {
                for (Restaurant* r : all<Restaurant>(c->restaurants())) steps.push_back(does(0x4e22c0, c, {at(r), at(w)}));
                steps.push_back(does(0x4ddca0, c, {at(w)}));
            }
            for (sim::AdCampaign* a : all<sim::AdCampaign>(c->campaigns())) for (const uint32_t remove : {0u, 1u}) steps.push_back(does(0x4e3ab0, c, {at(a), remove}));
        }
        compare_each(test, steps, prepare);
        // New staff goes to the headquarters.
        for (Company* c : companies()) for (int32_t i = 0; i < game.people().count; i += 7) {
            int32_t id = 0;
            sim::Person* const p = sim::from_address<sim::Person>(game.people().find(i, &id));
            if (!can_walk(p) || is_needed(p->role())) continue;
            const auto with_headquarters = [=] { vary_companies(6); c->headquarters() = sim::game().played_city().buildings().at<sim::Building>(5); };
            for (const uint32_t kind : {0x17u, 0x1du, 0x1eu, 0x1fu}) test.compare({does(0x4e2080, c, {uint32_t(id), kind})}, with_headquarters);
            if (i == 0) test.expect_effect({does(0x4e2080, c, {uint32_t(id), 0x17})}, with_headquarters);
        }
        // Somebody who is gone: the original crashes, so the native function is compared with doing nothing.
        for (sim::Person* p : all<sim::Person>(game.people())) {
            if (!can_walk(p) || p->inside() || is_needed(p->role())) continue;
            Company* const c = companies().front();
            const auto leave = [=] { GameStandsStill::forget_other_threads(); p->set_state(sim::State::Gone); return 0u; };
            const Comparison nothing = compare(leave, [=] { leave(); c->hire(p->id(), sim::Role::Guard); return 0u; });
            EXPECT_TRUE(nothing) << "hiring somebody who is gone: " << nothing;
            break;
        }
        const auto list = guest::alloc(sizeof(sim::List));
        // sub esp, 64; call 0x4e2a20; add esp, 64; ret. Entering original code leaves an address right below its stack pointer.
        const auto deeper = guest::alloc_pages(16, true);
        uint8_t code[] = {0x83, 0xec, 0x40, 0xe8, 0, 0, 0, 0, 0x83, 0xc4, 0x40, 0xc3};
        const uint32_t distance = 0x4e2a20 - (deeper + 8);
        std::memcpy(code + 4, &distance, 4);
        std::memcpy(guest::ptr(deeper), code, sizeof code);
        for (Company* c : companies()) {
            // Suppliers for all, and a stack of zeros: the original counts on top of what lies there.
            const auto suppliers = [=] {
                prepare();
                int32_t n = c->number();
                for (Company* any : companies()) for (sim::Warehouse* w : sim::items<sim::Warehouse>(any->warehouses())) w->supplier() = n++ % 6 - 1;
                if (!c->warehouses().count) for (Company* any : companies()) for (sim::Warehouse* w : sim::items<sim::Warehouse>(any->warehouses())) c->warehouses().add(w);
                guest::ref<sim::List>(list).create(0);
                const port::StackMemory here(16);
                std::memset(guest::ptr(guest::current()->stack_base), 0, here.at() - guest::current()->stack_base);
            };
            test.compare({does(deeper, c, {}, Result::Whole)}, suppliers);
            for (uint32_t i = kAny; i != 5; ++i) test.compare({does(0x4e2570, c, {list, i}), does(0x4e2410, c, {at(&game.played_city()), i == kAny ? 0 : at(&game.played_city().suppliers()[i])}, Result::Float)}, suppliers);
            test.compare({does(0x4e1990, c)}, prepare);
        }
        for (const uint32_t seed : {4u, 5u}) for (Company* c : companies())
            for (const uint32_t for_good : {0u, 1u}) test.compare({does(0x4e3900, c, {for_good})}, busy_companies(seed));
    });
}


// Written, read into a new object, written again and deleted. All bytes of the file are compared too.
TEST_P(SaveTest, SavedCompany) {
    on(GetParam(), [](FunctionTest& test) {
        const MemoryFile file;
        const guest::addr fresh = guest::alloc(Company::kBytes);
        for (uint32_t seed = 0; seed <= 2; ++seed) for (const int32_t version : {44, 45, 46}) for (Company* c : companies()) {
            SCOPED_TRACE(std::format("seed {}, version {}, company {}", seed, version, c->number()));
            const auto prepare = [&] {
                guest::ref<int32_t>(0x57c668) = version;
                // Rooms are read with the numbers that pictures had when the file was written. Here they are the present ones.
                for (int i = 0; i < 2500; ++i) guest::ref<int16_t>(guest::ref<guest::addr>(0x57c5cc) + 0x2e4f4 + uint32_t(i) * 2) = int16_t(i);
                if (seed) busy_companies(seed)();
                if (seed == 2) { c->contest_recipe() = c->recipes().at<sim::Recipe>(0); c->headquarters() = sim::game().played_city().buildings().at<sim::Building>(5); }
            };
            test.compare({does(0x4e1540, c, {file.stream})}, prepare);
            if (version < 45) { // the writer always writes the counts that old files do not have
                test.compare({does(0x4e1540, c, {file.stream})}, prepare);
                continue;
            }
            const auto* const o = guest::ptr(fresh);
            test.compare({does(0x4e1540, c, {file.stream}), does(0x4ddab0, o, {file.stream}, Result::Whole), does(0x4e1540, o, {file.stream}), does(0x4dd8d0, o, {1}, Result::Whole)}, prepare);
        }
        // Into an object that exists already.
        const auto* const existing = guest::ptr(fresh);
        for (Company* c : companies()) test.compare({does(0x4e1540, c, {file.stream}), does(0x4dd6b0, existing, {0}, Result::Whole), does(0x4e0f90, existing, {file.stream}), does(0x4e1540, existing, {file.stream})}, [] {
            guest::ref<int32_t>(0x57c668) = 46;
            for (int i = 0; i < 2500; ++i) guest::ref<int16_t>(guest::ref<guest::addr>(0x57c5cc) + 0x2e4f4 + uint32_t(i) * 2) = int16_t(i);
        });
        test.expect_effect({does(0x4e1540, sim::game().company_or_none(0), {file.stream})});
        // Files that end early or have nonsense where the number of recipes is.
        Company* const c = sim::game().company_or_none(0);
        constexpr uint32_t kUntilAdvertising = 64 + 4 + 4 + 1 + 190 + 8 + 4;
        for (const int32_t recipes : {-1, 10'001}) for (const int32_t version : {44, 46}) test.compare({does(0x4ddab0, guest::ptr(fresh), {file.stream}, Result::Whole)}, [&] {
            guest::ref<int32_t>(0x57c668) = version;
            guest::thiscall(0x54cc2b, file.stream, {at(c) + 8, 0x1e0});
            const uint32_t counts = file.data + kUntilAdvertising - (version == 44 ? 8 : 0);
            guest::ref<int32_t>(counts - 4) = -1;       // no headquarters
            guest::ref<int32_t>(counts) = 0;            // no advertising
            guest::ref<int32_t>(counts + 4) = recipes;
        });
    });
}
TEST_P(SaveTest, NewCompany) {
    on(GetParam(), [](FunctionTest& test) {
        const auto* const fresh = guest::ptr(guest::alloc(Company::kBytes));
        const auto prepare = [&](uint32_t seed) { return [=] { std::memset(guest::ptr(at(fresh)), 0xa5, Company::kBytes); sim::host().random_state() = seed; }; };
        for (uint32_t player = 0; player < 3; ++player) test.compare({does(0x4dd6b0, fresh, {player}, Result::Whole)}, prepare(1));
        for (uint32_t seed = 1; seed <= 3; ++seed) for (Company* c : companies()) {
            SCOPED_TRACE(std::format("seed {}, company {}", seed, c->number()));
            test.compare({does(0x4dd8f0, c)}, prepare(seed));
        }
        test.expect_effect({does(0x4dd6b0, fresh, {1})}, prepare(1));
        test.expect_effect({does(0x4dd8f0, companies().back())});
    });
}
TEST_P(SaveTest, OpeningAndClosingRestaurants) {
    on(GetParam(), [](FunctionTest& test) {
        for (Company* c : companies()) for (Restaurant* r : all<Restaurant>(c->restaurants())) {
            SCOPED_TRACE(std::format("company {}, restaurant {}", c->number(), r->number()));
            test.compare({does(0x4ddb80, c, {at(r)}, Result::Whole), does(0x4ddb80, c, {at(r)}, Result::Whole)});
            // Not with people who were put into other houses: they are sent away and find no way from where their figure is.
            for (uint32_t seed = 1; seed <= 2; ++seed) test.compare({does(0x4ddc10, c, {at(r)})}, [seed] { vary_companies(seed); });
            test.expect_effect({does(0x4ddb80, c, {at(r)})});
            test.expect_effect({does(0x4ddc10, c, {at(r)})});
        }
    });
}
TEST_P(SaveTest, Accounts) {
    on(GetParam(), [](FunctionTest& test) {
        const MemoryFile file;
        const auto fresh = guest::ptr(guest::alloc(sizeof(sim::Account)));
        std::vector<Step> steps;
        for (Company* c : companies()) {
            for (sim::Account* s : all<sim::Account>(c->accounts())) {
                steps.push_back(does(0x401150, s, {}, Result::Float));
                steps.push_back(does(0x401170, s, {}, Result::Float));
                steps.push_back(does(0x401200, s, {file.stream}));
                steps.push_back(does(0x401000, fresh, {file.stream}, Result::Whole));
                steps.push_back(does(0x401200, fresh, {file.stream}));
            }
            test.compare({does(0x401040, fresh, {3, 2001, at(c)}, Result::Whole)});
        }
        test.compare(steps);
        test.compare({does(0x4010f0, fresh, {5, 2004}, Result::Whole)});
        test.compare({does(0x401000, fresh, {0}, Result::Whole)});
        test.compare({does(0x401200, companies()[0]->accounts().at<sim::Account>(0), {file.stream}), does(0x401190, fresh, {file.stream})});
        test.expect_effect({does(0x401040, fresh, {3, 2001, at(companies()[0])})});
        test.expect_effect({does(0x4010f0, fresh, {5, 2004})});
        for (const guest::addr f : {0x401200u}) test.expect_effect({does(f, companies()[0]->accounts().at<sim::Account>(0), {file.stream})});
    });
}

TEST_F(CompanyCompare, FurnitureAndIngredients) {
    on("staff-and-chair.piz", [](FunctionTest& test) {
        sim::Game& game = sim::game();
        std::vector<Step> steps;
        const auto wide = guest::alloc(8);
        for (sim::FurnitureType* t : all<sim::FurnitureType>(game.furniture_types())) {
            for (Company* c : companies()) steps.push_back(does(0x4e4060, t, {at(c->leader())}, Result::Float));
            steps.push_back(does(0x4e4160, t, {wide, wide + 4}));
            steps.push_back(does(0x4e4180, t, {}, Result::Whole));
            for (uint32_t d = 0; d < 8; ++d) { steps.push_back(does(0x4e41a0, t, {d}, Result::Whole)); for (const int s : {0, 3}) steps.push_back(does(0x4e42c0, t, {uint32_t(t->tiles(0)[s]), d}, Result::Whole)); }
        }
        for (uint32_t s = kAny; s != 2502; ++s) steps.push_back({0x4e4140, 0, {s}, Result::Whole});
        for (int i = 0; i < sim::kIngredients; ++i) for (int k = 0; k < 5; ++k)
            for (const guest::addr f : {0x4e47e0u, 0x4e4810u}) steps.push_back(does(f, game.ingredient(i).get(), {}, Result::Byte));
        for (uint32_t seed = 1; seed <= 3; ++seed) test.compare(steps, [seed] { vary_companies(seed); });
        test.expect_different_answers();
        // The tables that are made when a game begins, once more.
        test.compare({does(0x4e41c0, &game)});
        test.compare({does(0x4e4930, &game)});
        test.expect_effect({does(0x4e41c0, &game)});
        test.expect_effect({does(0x4e4930, &game)});
        for (int32_t category = -1; category <= 13; ++category) {
            auto* const t = game.furniture_types().at<sim::FurnitureType>(3);
            test.compare({does(0x4e4060, t, {at(companies()[0]->leader())}, Result::Float)}, [=] { t->kind() = category; t->oven_size() = category - 5.37; });
        }
    });
}

TEST_P(SaveTest, Influence) {
    on(GetParam(), [](FunctionTest& test) {
        std::vector<Step> steps;
        const MemoryFile file;
        std::vector<sim::Influence*> circles;
        for (sim::Building* b : all<sim::Building>(sim::game().played_city().buildings())) if (sim::Influence* const i = b->influence().get()) circles.push_back(i);
        ASSERT_FALSE(circles.empty());
        const auto vary = [&](uint32_t seed) {
            vary_companies(seed);
            std::mt19937 engine(seed);
            constexpr double kLimits[] = {0, 1.5, -1.5, 30, -30, 250, -250};
            for (sim::Influence* i : circles) {
                if (engine() % 2 && !companies().empty()) i->company() = companies()[engine() % companies().size()]->number();
                i->advertising() = kLimits[engine() % 7] + double(engine() % 3) / 3;
                i->base() = int32_t(engine() % 4 * 60);
                i->medals() = int32_t(engine() % 60);
                i->advertised() = engine() % 2;
            }
        };
        for (sim::Influence* i : circles) {
            steps.push_back(does(0x4e4490, i, {}, Result::Whole));
            if (i->company() != -1) for (int k = 0; k < 4; ++k) steps.push_back(does(0x4e46f0, i));
            for (const double limit : {0.0, 20.0, -20.0, 1000.0, -1000.0}) {
                uint32_t w[4];
                const double step = limit / 36;
                std::memcpy(w, &step, 8); std::memcpy(w + 2, &limit, 8);
                steps.push_back(does(0x4e4670, i, {w[0], w[1], w[2], w[3]}));
                steps.push_back(does(0x4e4490, i, {}, Result::Whole));
            }
            for (const guest::addr f : {0x4e43f0u, 0x4e4440u}) steps.push_back(does(f, i, {file.stream}));
            if (i->company() != -1) steps.push_back(does(0x4e45e0, i));
            for (uint32_t size = 0; size < 5; ++size) steps.push_back(does(0x4e43a0, i, {size}));
            steps.push_back(does(0x4e4760, i, {1}));
        }
        for (uint32_t seed = 1; seed <= 20; ++seed) test.compare(steps, [&] { vary(seed); });
        const auto fresh = guest::alloc(0x20);
        for (uint32_t size = 0; size < 4; ++size) test.compare({does(0x4e42f0, guest::ptr(fresh), {size, 3}, Result::Whole), does(0x4e4340, guest::ptr(fresh), {size}, Result::Whole)});
        test.compare({does(0x4e43f0, circles[0], {file.stream}), does(0x4e4370, guest::ptr(fresh), {file.stream}, Result::Whole), does(0x4e4320, guest::ptr(fresh), {1}, Result::Whole)});
        test.expect_different_answers({0x4e42f0, 0x4e4340, 0x4e4370, 0x4e4320});
    });
}
