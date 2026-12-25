#include "installed_parts.h"
#include <algorithm>
#include <cstring>
#include "sim/account.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/items.h"
#include "sim/new_list.h"
#include "sim/person.h"
#include "sim/player.h"
#include "sim/recipe.h"
#include "sim/restaurant.h"
#include "sim/rivals.h"
#include "sim/settings.h"

// Goals of missions, requests to maps, the creation of people and the object of the computer players, as installed.
using namespace pc2;
using namespace pc2::live;
using guest::addr, guest::ptr, guest::ref, guest::thiscall, guest::to_guest;
using sim::items;
namespace {
constexpr uint32_t kNone = uint32_t(-1);
int32_t dice(int32_t low, int32_t high) { return low + int32_t(sim::random().in_range(0, uint32_t(high - low))); }
sim::City& city() { return *sim::game().city(sim::game().current_city()); }
sim::Company& own_company() { return *sim::game().company(sim::game().own_company()); }
std::vector<sim::Restaurant*> all_restaurants() {
    std::vector<sim::Restaurant*> v;
    for (int i = 0; i < sim::kCompanies; ++i) if (auto* c = sim::game().company_or_none(i)) for (auto* r : items<sim::Restaurant>(c->restaurants())) v.push_back(r);
    return v;
}
addr filled(uint32_t bytes, uint8_t with) { const addr a = guest::alloc(bytes); std::memset(ptr(a), with, bytes); return a; }

class GoalsCompare : public Compare, public testing::WithParamInterface<const char*> {
protected:
    void SetUp() override {
        Compare::SetUp();
        if (IsSkipped() || HasFatalFailure()) return;
        load(GetParam());
        if (HasFatalFailure()) return;
        replace(Stream::kWrite, Stream::write, 8);
        replace(Stream::kRead, Stream::read, 8);
    }
};
std::string name_of(const testing::TestParamInfo<const char*>& i) {
    std::string s(i.param, std::strlen(i.param) - 4);
    std::ranges::replace(s, '-', '_');
    return s;
}
INSTANTIATE_TEST_SUITE_P(Saves, GoalsCompare, testing::Values("third-quarter.piz", "one-restaurant.piz", "campaign-london.piz"), name_of);

// Anything that a goal asks for, near the limits.
void change_the_world() {
    sim::Company& own = own_company();
    constexpr double kLimits[] = {100'000, 250'000, 500'000, 1'000'000, 2'000'000};
    own.money() = kLimits[dice(0, 4)] + dice(-1, 1);
    for (int i = 0; i < sim::kCompanies; ++i) if (auto* c = sim::game().company_or_none(i)) c->headquarters().value = dice(0, 3) ? c->headquarters().value : 0;
    const bool rich = dice(0, 1);
    for (auto* r : all_restaurants()) {
        r->bought() = uint8_t(dice(0, 3) > 0);
        r->size() = dice(rich, 2);
        r->stars() = dice(0, 1) ? 0 : dice(1, 5);
        constexpr int kStyles[] = {1, 1, 1, 1, 3, 3, 0, 2, 4};
        r->style_of_room() = kStyles[dice(0, 8)];
    }
    const int friendly = dice(0, 3), visitors = dice(0, 3), favourite = dice(0, 5);
    for (auto* p : items<sim::Person>(sim::game().people()))
        for (int c = 0; c < sim::kCompanies; ++c) {
            p->opinion(c) = friendly == 0 ? 10 : dice(-10 * friendly, 100);
            p->visits(c) = visitors == 0 ? 0 : c == favourite ? dice(0, 40) : dice(0, 3 * visitors);
        }
    sim::game().clock().days = uint16_t(dice(0, 3) ? sim::game().clock().days : dice(1, 200));
}
// What the own company has of all that the companies have, in percent: visits, sales and pizzas; and the best staff or not.
void share_the_market(int32_t percent) {
    const int32_t own = own_company().number(), yesterday = sim::game().clock().days - 1;
    int32_t rival = -1;
    for (int i = 0; i < sim::kCompanies; ++i) if (i != own && sim::game().company_or_none(i)) rival = i;
    const auto part = [&](int32_t c) { return c == own ? percent : c == rival ? 100 - percent : 0; };
    for (auto* p : items<sim::Person>(sim::game().people())) for (int c = 0; c < sim::kCompanies; ++c) p->visits(c) = part(c);
    for (int i = 0; i < sim::kCompanies; ++i) {
        sim::Company* const c = sim::game().company_or_none(i);
        if (!c) continue;
        for (auto* a : items<sim::Account>(c->accounts())) std::fill_n(a->income(), sim::kIncomes, 0.0f);
        if (auto* const a = c->accounts().at<sim::Account>(0)) a->income()[0] = float(part(i) * 1000);
        bool first = true;
        for (auto* r : items<sim::Recipe>(c->recipes())) {
            if (!r->sales()) {              // was never sold
                r->sales() = sim::new_list();
                r->sales()->add(new (sim::host().allocate(sizeof(sim::Sale))) sim::Sale{});
            }
            for (auto* sale : items<sim::Sale>(*r->sales())) {
                sale->day = first ? yesterday : yesterday - 1;
                sale->count = part(i);
                first = false;
            }
        }
        for (auto* r : items<sim::Restaurant>(c->restaurants()))
            for (int e = 0; e < r->staff().count; ++e) r->staff().at<sim::Shift>(e)->employee->base_skill() = part(i);
    }
}
// Everything that the goal needs, unless the dice say that something is missing.
void help(int32_t kind) {
    sim::Company& own = own_company();
    sim::List& restaurants = own.restaurants();
    share_the_market(dice(0, 2) ? dice(45, 85) : dice(5, 44));
    if (restaurants.count) while (restaurants.count < dice(4, 8)) restaurants.add(restaurants.find(0)); // the same one several times
    for (auto* r : items<sim::Restaurant>(restaurants)) {
        if (kind == sim::Goals::kFiveLargest || kind == sim::Goals::kLargerRestaurant) { r->bought() = 1; r->size() = 2; }
        if (auto* const a = r->accounts().at<sim::Account>(r->accounts().count - 1)) {
            a->day() = sim::game().clock().days;
            std::fill_n(a->expenses(), sim::kExpenses, 0.0f);
            a->expenses()[1] = 500;
            a->income()[0] = float(500 + dice(-1, 3));
        }
    }
    if (!own.headquarters()) own.headquarters().value = city().buildings().find(0);
    city().headquarters_level()[own.number()] = dice(1, 7);
    int32_t stations = dice(1, 5);
    for (auto* b : items<sim::Building>(city().buildings())) if (kind == sim::Goals::kPoliceStations && b->facing() != -1 && stations-- > 0) b->type() = sim::BuildingType::Police;
    if (kind != sim::Goals::kOwnIngredients) return;
    if (own.warehouses().count) {
        int i = 0;
        for (auto* r : items<sim::Restaurant>(restaurants)) own.warehouses().at<sim::Warehouse>(0)->customers()[i++] = {1, r->number(), 0};
    } else restaurants.clear();                 // nobody needs any
}
// With the bytes of a goal object that the game has not made.
sim::Goals& goals_at(addr a) { return ref<sim::Goals>(a); }
} // namespace

TEST_P(GoalsCompare, Object) {
    on_guest([] {
        const addr object = filled(0xd8, 0xcd);
        same("create", [&] {
            Hash h;
            auto& settings = ref<sim::GameSettings>(0x57bb20);
            for (const uint8_t free_game : {0, 1})
                for (const int32_t play_time : {1, 5, 11})
                    for (const int32_t rule : {0, 1, 2, 9}) {
                        settings.free_game = free_game;
                        settings.play_time = play_time;
                        for (int i = 0; i < 3; ++i) { settings.goals[i] = play_time + i; city().file().goals[i] = rule * 3 + i; }
                        city().file().special = rule;
                        city().file().play_time = play_time * 2;
                        add(h, thiscall(0x4f5df0, object, {0}));
                        add_all(h, ptr(object), 0xd8);
                    }
            return h.value();
        });
        same("progress, save and load", [&] {
            Hash h;
            sim::Goals& goals = goals_at(object);
            thiscall(0x4f5df0, object, {0});
            for (int i = 0; i < 3; ++i) goals.kind(i) = 5 + i * 1;
            goals.kind(2) = 6; // twice the same
            for (uint32_t kind = 0; kind < 44; ++kind) {
                thiscall(0x4f5f70, object, {kind, kind * 100 + 3});
                thiscall(0x4f5fa0, object, {kind});
                add(h, uint32_t(goals.progress(int(kind))));
            }
            for (int i = 4; i < 0xd8; ++i) if (i < 0x10 || i >= 0xc0) ref<uint8_t>(object + uint32_t(i)) = uint8_t(i * 7);
            Stream::bytes.clear();
            thiscall(0x4f5ee0, object, {object});       // nothing looks at the stream itself
            add_all(h, Stream::bytes.data(), Stream::bytes.size());
            for (const addr load : {0x4f5e50u, 0x4f5df0u}) {
                const addr copy = filled(0xd8, 0xab);
                Stream::read_at = 0;
                thiscall(load, copy, {object});
                add(h, uint32_t(Stream::read_at));
                add_all(h, ptr(copy), 0xd8);
            }
            thiscall(0x4f5fc0, object);
            return h.value();
        });
    });
}

// Where the player has restaurants, every goal has to be reached in some of the worlds and missed in others.
TEST_P(GoalsCompare, Check) {
    on_guest([] {
        const addr object = filled(0xd8, 0);
        const bool has_restaurants = own_company().restaurants().count;
        const bool rivals_have_staff = std::ranges::any_of(all_restaurants(), [](sim::Restaurant* r) { return r->company() != own_company().number() && r->staff().count; });
        thiscall(0x4f5df0, object, {0});
        for (int32_t kind = 0; kind < sim::Goals::kKinds; ++kind) {
            const std::string name = "goal " + std::to_string(kind);
            const uint32_t reached = same(name.c_str(), [&] {
                uint32_t yes = 0, no = 0, round = 0;
                for_seeds(40, [&] {
                    change_the_world();
                    if (++round > 8 && dice(0, 3)) help(kind); // some help lasts for all later worlds
                    ref<uint8_t>(0x57bb20) = uint8_t(dice(0, 1));
                    sim::Goals& goals = goals_at(object);
                    for (int i = 0; i < 3; ++i) { goals.kind(i) = -1; goals.achieved(i) = 0; }
                    goals.is_won() = 0;
                    goals.kind(dice(0, 2)) = kind;
                    goals.hours_left() = dice(0, 1);
                    constexpr int32_t kProgress[] = {0, 1, 2, 9, 10, 39'999, 40'000};
                    goals.progress(kind) = kProgress[dice(0, 6)];
                    thiscall(0x4f5fd0, object, {dice(0, 4) ? 0u : 7u, 0});
                    ++(goals.achieved(0) || goals.achieved(1) || goals.achieved(2) ? yes : no);
                });
                return yes | no << 16;
            });
            if (!has_restaurants) continue;
            EXPECT_GT(reached & 0xffff, 0u) << name << " was never reached";
            if (kind != sim::Goals::kBestWorkers || rivals_have_staff) { EXPECT_GT(reached >> 16, 0u) << name << " was always reached"; }
        }
        same("three at once", [&] {
            Hash h;
            for_seeds(150, [&] {
                change_the_world();
                if (dice(0, 1)) help(dice(0, 43));
                sim::Goals& goals = goals_at(object);
                // Those that leave something in the counter that all share, before those that begin with it.
                constexpr int32_t kShared[] = {4, 5, 9, 10, 12, 15, 16, 21, 22, 27};
                for (int i = 0; i < 3; ++i) { goals.kind(i) = dice(0, 1) ? kShared[dice(0, 9)] : dice(-1, 43); goals.achieved(i) = uint8_t(dice(0, 5) == 0); }
                goals.is_won() = 0;
                goals.hours_left() = 5;
                for (int r = 0; r < 6; ++r) sim::game().rivals()->rival(r).state() = sim::Plan(dice(0, 9) ? 24 : 3);
                thiscall(0x4f5fd0, object, {uint32_t(dice(0, 1)), uint32_t(dice(0, 9) == 0)});
                add_all(h, ptr(object + 0xc0), 0x18);
            });
            return h.value();
        });
        same("hours", [&] {
            Hash h;
            for (const int32_t left : {3, 1, 0})
                for (const uint32_t won : {0u, 1u})
                    for (const uint8_t free_game : {0, 1}) {
                        ref<uint8_t>(0x57bb20) = free_game;
                        sim::Goals& goals = goals_at(object);
                        for (int i = 0; i < 3; ++i) { goals.kind(i) = sim::Goals::kEvent1; goals.achieved(i) = 0; }
                        goals.progress(1) = 0;
                        goals.hours_left() = left;
                        goals.is_won() = uint8_t(won);
                        ref<uint32_t>(0x57c5c0) = 0;
                        thiscall(0x4f6b80, object, {5});
                        add(h, ref<uint32_t>(0x57c5c0));
                        add_all(h, ptr(object + 0xc0), 0x18);
                    }
            guest::call(0x4f6b50);
            return h.value();
        });
    });
}

TEST_P(GoalsCompare, Maps) {
    on_guest([] {
        std::vector<sim::Map*> maps{city().map().get()};
        for (auto* r : all_restaurants()) if (maps.size() < 5) maps.push_back(r->map().get());
        const addr out = guest::alloc(1024);
        same("floors", [&] {
            Hash h;
            for (sim::Map* m : maps) for_seeds(12, [&] {
                for (uint32_t how = 0; how < 8; ++how) add(h, thiscall(0x4f50d0, to_guest(m), {how & 1, how >> 1 & 1, how >> 2}));
                add(h, thiscall(0x4f5260, to_guest(m)));
                add(h, thiscall(0x4f55e0, to_guest(m), {out}));
                add_all(h, ptr(out), 81 * 8);
                for (int i = 0; i < 30; ++i) if (sim::Cell* const c = m->cell(dice(0, m->cell_count() - 1)); c->state && m != maps[0]) c->state->object.sprite = dice(0x17, 0x22); // dirt
            });
            return h.value();
        });
        same("beside furniture", [&] {
            Hash h;
            const auto& people = sim::game().people();
            for_seeds(6, [&] {
                for (auto* r : all_restaurants())
                    for (int p = dice(0, 9); p < people.count; p += std::max(people.count / 12, 1)) {
                        for (auto* f : items<sim::Furniture>(r->furniture())) if (dice(0, 2) == 0) f->condition() = dice(0, 1) * 50;
                        ref<uint32_t>(out) = ref<uint32_t>(out + 4) = 0x5555;
                        add(h, thiscall(0x4f5310, to_guest(r->map().get()), {people.find(p), to_guest(r), out, out + 4}));
                        add_all(h, ptr(out), 8);
                    }
            });
            return h.value();
        });
        same("pictures", [&] {
            Hash h;
            auto& area = sim::map_ports().changed_area();
            area.clear();
            for (sim::Map* m : maps) {
                m->ghost()->state->object.sprite = m->cell(m->cell_count() / 2)->state ? m->cell(m->cell_count() / 2)->state->object.sprite : -1;
                m->ghost()->x = m->view_x() + 200;
                m->ghost()->y = m->view_y() + 150;
                for (const int32_t placing : {-1, 1}) { sim::game().placed_column() = placing; thiscall(0x4f58e0, to_guest(m)); }
                thiscall(0x4f5c20, to_guest(m), {out});
                add_all(h, ptr(out), 16);
                for (int32_t i = 0; i < m->cell_count(); i += 7) {
                    sim::Cell* const c = m->cell(i);
                    if (!c->state) continue;
                    thiscall(0x4f5990, to_guest(m), {to_guest(c), out});
                    add_all(h, ptr(out), 16);
                    if (m->library()->sprite(c->state->object.sprite)) {
                        thiscall(0x4f5730, to_guest(m), {to_guest(c), out, out + 4, out + 8, out + 12});
                        add_all(h, ptr(out), 16);
                    }
                    if (i % 5 == 0) { thiscall(0x4f5990, to_guest(m), {to_guest(c), 0}); thiscall(0x4f5bb0, to_guest(m), {to_guest(c)}); }
                    thiscall(0x4f5770, to_guest(m), {uint32_t(i), uint32_t(i % 7)});
                    for (const uint32_t lights : {1u, 2u, 2u}) thiscall(0x4f57a0, to_guest(m), {uint32_t(i), lights});
                    if (i % 3 == 0) guest::call(0x4f5db0, {to_guest(c)});
                }
            }
            guest::call(0x4f5db0, {0});
            ref<addr>(0x58072c) = 0;        // as while a new game is being made
            for (int32_t i = 0; i < maps[0]->cell_count(); i += 101) thiscall(0x4f57a0, to_guest(maps[0]), {uint32_t(i), 3});
            return h.value();
        });
        if (maps.size() > 1) same("flooring", [&] {
            for (const char* const name : {"belag_01.spr", "nothing.spr"}) {
                std::strcpy(ptr<char>(out), name);
                thiscall(0x4f5660, to_guest(maps[1]), {out});
            }
            return 1u;
        });
        same("list of places", [&] {
            Hash h;
            const addr list = guest::alloc(sizeof(sim::List));
            thiscall(0x4013a0, list, {0});
            const auto& buildings = city().buildings();
            for_seeds(3, [&] {
                thiscall(0x4d87f0, to_guest(&city()), {list});
                add(h, uint32_t(ref<sim::List>(list).count));
                for (auto* b : items<sim::Building>(buildings)) if (dice(0, 9) == 0) {
                    b->type() = sim::BuildingType(dice(0x0f, 0x1c));
                    b->next_type() = sim::BuildingType(dice(0, 1) ? 0x1c : dice(0, 0x22));
                    b->company() = dice(-1, 1);
                    b->premises() = dice(0, 1) ? 100'000 + dice(0, 3) : -1;
                }
            });
            return h.value();
        });
    });
}

TEST_P(GoalsCompare, People) {
    on_guest([] {
        const addr memory = filled(sim::Person::kBytes * 4, 0xcd);
        const auto restaurants = all_restaurants();
        for (uint32_t role = 0; role < 0x30; ++role) {
            if (role == 8 || role == 0x15 || role == 0x19 || (role >= 0x24 && role < 0x2b)) continue; // nobody has these
            same(("create role " + std::to_string(role)).c_str(), [&] {
                Hash h;
                seed(77 + role);
                // Policemen come from a station. Without one the original crashes; the game only sends them from one.
                for (auto* b : items<sim::Building>(city().buildings())) if (role == 0x0d && b->door() != -1 && b->facing() != -1) { b->type() = sim::BuildingType::Police; break; }
                for (uint32_t look : {0u, 1u})
                    for (const bool inside : {false, true}) {
                        if (inside && (restaurants.empty() || role == 0x10)) continue;
                        const uint32_t job = role == 0x10 ? look * 2 : kNone;
                        std::memset(ptr(memory), 0xcd, sim::Person::kBytes);
                        add(h, thiscall(0x504610, memory, {role, uint32_t(city().number()), look, inside ? to_guest(restaurants[role % restaurants.size()]) : 0, job}));
                        add_all(h, ptr(memory), sim::Person::kBytes);
                        if (role % 3 == 0) thiscall(0x504a20, memory);
                    }
                return h.value();
            });
        }
        same("figures", [&] {
            Hash h;
            for_seeds(8, [&] {
                const auto& people = sim::game().people();
                for (int i = 0; i < 12; ++i) {
                    auto& p = *people.at<sim::Person>(dice(0, people.count - 1));
                    p.role() = sim::Role(dice(0, 3) ? int32_t(p.role()) : dice(0x0d, 0x1e));
                    p.condition() = sim::Condition(dice(0, 1) ? -1 : dice(1, 6));
                    if (p.role() == sim::Role::JobSeeker) p.role() = sim::Role::Guard;
                    constexpr int32_t kShown[] = {-1, 0x0d, 0x14, 0x17, 0x1d, 0x1e, 0x23, 0x29, 0x2a, 0x2b, 0x2c, 0x2d, 0x2e, 0x2f};
                    thiscall(0x504e90, to_guest(&p), {uint32_t(dice(0, 1)), uint32_t(kShown[dice(0, 13)]), kNone});
                    add(h, to_guest(p.figure().get()));
                }
            });
            return h.value();
        });
        same("countdowns", [&] {
            Hash h;
            auto& p = *sim::game().people().at<sim::Person>(0);
            seed(5);
            for (int32_t role = 0; role < 0x30; ++role)
                for (uint32_t kind = 0; kind < 12; ++kind) {
                    p.role() = sim::Role(role);
                    thiscall(0x504a90, to_guest(&p), {kind});
                    add(h, uint32_t(p.countdown()));
                    add(h, uint32_t(p.countdown_start()));
                }
            return h.value();
        });
        same("save and load", [&] {
            Hash h;
            const auto& people = sim::game().people();
            for (int i = 0; i < people.count; i += std::max(people.count / 25, 1)) {
                Stream::bytes.clear();
                Stream::read_at = 0;
                thiscall(0x5053d0, people.find(i), {memory});
                thiscall(0x5049a0, memory, {memory});
                add(h, uint32_t(Stream::read_at));
                add_all(h, ptr(memory), sim::Person::kBytes);
            }
            return h.value();
        });
    });
}

TEST_P(GoalsCompare, ComputerPlayers) {
    replace(0x54f167, [](guest::Call& c) { ref<uint32_t>(c.args[2] + 0x10) = c.args[0]; c.r.eax = 5; }, 0); // no thread begins in a copy; notes its function
    on_guest([] {
        constexpr uint32_t kBytes = 0x3c + 6 * 0x168;
        const addr memory = filled(kBytes, 0xcd);
        const addr real = to_guest(sim::game().rivals().get());
        same("save and load", [&] {
            Hash h;
            for (const uint32_t bytes : {0x168u, 0x100u}) {
                Stream::bytes.clear();
                Stream::read_at = 0;
                thiscall(0x4f6e20, real, {memory});
                add_all(h, Stream::bytes.data(), Stream::bytes.size());
                std::memcpy(Stream::bytes.data(), &bytes, 4);
                thiscall(0x4f6dd0, memory, {memory});
                add(h, uint32_t(Stream::read_at));
                add_all(h, ptr(memory), kBytes);
            }
            return h.value();
        });
        same("create and destroy", [&] {
            Hash h;
            for (const uint32_t stopped : {1u, 0u}) { // the second time the thread hangs, for four seconds
                add(h, thiscall(0x4f6d30, memory));
                add_all(h, ptr(memory), 0x20);
                ref<uint32_t>(memory + 4) = stopped;
                thiscall(0x4fc720, memory);
                add_all(h, ptr(memory), 0x20);
            }
            return h.value();
        });
    });
}
