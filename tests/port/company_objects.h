#pragma once
// Companies of a loaded game with staff, a past and unusual numbers, and files in memory: for the comparisons of companies and of the game.
#include "compare_functions.h"
#include "port/company.h"
#include "port/port.h"
#include <random>
#include "sim/ad_campaign.h"
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/furniture.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/influence.h"
#include "sim/ingredient.h"
#include "sim/items.h"
#include "sim/person.h"
#include "sim/player.h"
#include "sim/recipe.h"
#include "sim/restaurant.h"
#include "sim/warehouse.h"

namespace pc2::live {
using sim::Company;
using sim::Restaurant;
constexpr uint32_t kAny = uint32_t(-1);
inline guest::addr at(const void* p) { return guest::to_guest(p); }
inline std::vector<Company*> companies() {
    std::vector<Company*> out;
    for (int i = 0; i < sim::kCompanies; ++i) if (Company* c = sim::game().company_or_none(i)) out.push_back(c);
    return out;
}
template <class T> std::vector<T*> all(const sim::List& l) {
    std::vector<T*> out;
    for (T* o : sim::items<T>(l)) out.push_back(o);
    return out;
}
inline std::vector<guest::addr> restaurants_and_none(Company* c) {
    std::vector<guest::addr> out{0};
    for (Restaurant* r : sim::items<Restaurant>(c->restaurants())) out.push_back(at(r));
    return out;
}

// The city looks for these people and has to find somebody.
inline bool is_needed(sim::Role r) { return r == sim::Role::Mayor || r == sim::Role::Official || r == sim::Role::Policeman; }
// Who is gone stays in the list until the hour ends, but has no place on a map any more. The original crashes when it sends him somewhere.
inline bool can_walk(sim::Person* p) { return p && p->map(); }
// People from the street work for the companies: every kind, inside and outside, with every task.
inline void employ_people() {
    using sim::Role; using sim::Job;
    constexpr Role kKinds[] = {Role::Guard, Role::Thug, Role::Gangster, Role::Courier};
    constexpr Job kTasks[] = {Job::None, Job::Harass, Job::PlantBomb, Job::ReleaseRats, Job::BlowUpHeadquarters, Job::Fight, Job::ReleaseCockroaches, Job::ReleaseWoodworms, Job::PlantStinkBomb,
                               Job::Abduct, Job::SmashFurniture, Job::FrightenGuests, Job::PlantFireBomb, Job::Protect, Job::DemandProtectionMoney, Job::CollectProtectionMoney, Job::BlowUpWarehouse};
    std::mt19937 engine(5);
    const auto dice = [&](size_t n) { return size_t(engine()) % n; };
    const auto everybody = companies();
    std::vector<sim::Building*> houses;
    for (Company* c : everybody) {
        for (Restaurant* r : sim::items<Restaurant>(c->restaurants())) houses.push_back(r->building().get());
        if (c->headquarters()) houses.push_back(c->headquarters().get());
    }
    sim::Game& game = sim::game();
    for (int32_t i = 0; i < game.people().count; ++i) {
        int32_t id = 0;
        auto* const p = sim::from_address<sim::Person>(game.people().find(i, &id));
        if (dice(3) == 0 || is_needed(p->role()) || !can_walk(p)) continue;
        Company* const c = everybody[dice(everybody.size())];
        p->hired_by() = c->number();
        p->job() = kTasks[dice(std::size(kTasks))];
        p->health() = int32_t(dice(101));
        if (dice(5) == 0) { p->role() = Role::Punk; if (!houses.empty()) p->building() = houses[dice(houses.size())]; continue; }
        const Role kind = kKinds[dice(4)];
        p->role() = kind;
        if (dice(2)) p->job() = kind == Role::Guard ? Job::Protect : Job::None;
        const auto rs = all<Restaurant>(c->restaurants());
        p->partner() = rs.empty() || dice(4) == 0 ? -1 : rs[dice(rs.size())]->number();
        if (!houses.empty()) {
            p->inside() = dice(3) == 0;
            (p->inside() ? p->pizzeria() : p->building()) = houses[dice(houses.size())];
            p->hidden() = dice(4) != 0;
        }
        auto* const e = guest::ptr<sim::Henchman>(guest::alloc(sizeof(sim::Henchman)));
        *e = {id, kind};
        c->staff().add(at(e));
    }
}
// The saved games are young: guests, sales, headquarters and posters are invented here.
inline void invent_past(std::mt19937& engine) {
    sim::City& city = sim::game().played_city();
    const auto number = [&](int32_t low, int32_t high) { return low + int32_t(engine() % uint32_t(high - low + 1)); };
    const auto fill = [&](Restaurant* r, uint32_t from, uint32_t to, bool money) {
        for (uint32_t a = from; a < to; a += 4) money ? void(r->field<float>(a) = float(number(0, 90'000)) / 7) : void(r->field<int32_t>(a) = number(0, 900));
    };
    std::vector<sim::Building*> walls;
    for (sim::Building* b : sim::items<sim::Building>(city.buildings())) if (b->type() == sim::BuildingType::Poster && b->influence()) walls.push_back(b);
    const auto fill_accounts = [&](const sim::List& l) {
        for (sim::Account* s : sim::items<sim::Account>(l)) {
            for (int i = 0; i < sim::kIncomes; ++i) s->income()[i] = float(number(0, 90'000)) / 7;
            for (int i = 0; i < sim::kExpenses; ++i) s->expenses()[i] = float(number(0, 90'000)) / 7;
        }
    };
    const int32_t quarter = sim::game().quarter();
    for (Company* c : companies()) {
        fill_accounts(c->accounts());
        for (Restaurant* r : sim::items<Restaurant>(c->restaurants())) {
            r->bought() = uint8_t(number(0, 1));
            fill_accounts(r->accounts());
            fill(r, 0x44, 0x2cc, false);                // guests by group and time, today and yesterday
            fill(r, 0x2cc, 0x554, true);                // sales
            fill(r, 0x554, 0x14a8, false);              // guests by day, lost guests, use of capacity
        }
        for (sim::Recipe* r : sim::items<sim::Recipe>(c->recipes())) {
            for (int32_t kind = 1; kind < sim::kIngredientKinds; ++kind) r->share(kind) = number(0, 60);
            for (int32_t n = number(0, 12); n > 0; --n)
                r->add_sale({number(1, 300), float(number(-900, 9000)) / 7, float(number(1, 90'000)) / 7, number(0, 40), std::max(0, quarter - number(0, 2)), number(0, 3), number(0, 7)});
        }
        if (number(0, 3)) c->headquarters() = city.buildings().at<sim::Building>(number(0, city.buildings().count - 1));
        for (sim::Building* wall : walls) {
            if (number(0, 5) || !c->restaurants().count) continue;
            auto* const a = guest::ptr<sim::AdCampaign>(guest::alloc(sim::AdCampaign::kBytes));
            a->vtable() = 0x55c688;
            a->running() = number(0, 1);
            a->kind() = sim::AdCampaign::Kind::Poster;
            a->restaurant() = c->restaurants().at<Restaurant>(0)->number();
            a->daily_cost() = number(0, 900);
            a->place() = wall->place();
            c->campaigns().add(a);
        }
    }
}
// Numbers that differ from company to company and test the rules at their limits.
inline void vary_companies(uint32_t seed) {
    std::mt19937 engine(seed);
    invent_past(engine);
    const auto number = [&](int low, int high) { return low + int32_t(engine() % uint32_t(high - low + 1)); };
    sim::City& city = sim::game().played_city();
    for (Company* c : companies()) {
        for (int32_t* v : {&c->contests_won(), &c->contests_started(), &c->annoyances(), &c->attacks(), &c->bombs_set(), &c->kills(), &c->bombs_foiled(), &c->missions_achieved(), &c->missions_failed()})
            *v = number(0, 5);
        c->headquarters_level_since() = number(0, 3);
        city.headquarters_level()[c->number()] = number(0, 6);
        city.police_donations()[c->number()] = number(0, 5000);
        city.mayor_donations()[c->number()] = number(0, 5000);
        city.official_favour()[c->number()] = number(-250, 250);
        c->guard_level() = number(1, 3); c->thug_level() = number(1, 3); c->gangster_level() = number(1, 3);
        c->leader()->learned_talents()[number(0, 5)] = number(0, 3);
        c->hours_in_debt() = number(0, 60);
        for (int i = 0; i < sim::kCompanies; ++i) {
            c->protects()[i] = sim::game().company_or_none(i) && i != c->number() && number(0, 1);
            c->protection_price()[i] = number(0, 9000);
        }
    }
    sim::Missions& m = sim::game().missions();
    for (int32_t* v : {&m.stronger_gangsters(), &m.weaker_gangsters(), &m.healthier_guards(), &m.sicklier_guards(), &m.stronger_guards(), &m.weaker_guards(), &m.dear_guard_training(),
                       &m.larger_influence(), &m.small_influence(), &m.free_advertising(), &m.dear_advertising(), &m.mayor_gifts()}) *v = number(0, 2);
    m.cheap_supplier() = number(0, 6) * 100'000;
    m.dear_supplier() = number(0, 6) * 100'000;
}

class CompanyCompare : public Compare {
protected:
    static std::span<const port::Replacement> functions() {
        static const auto all = [] {
            std::vector<port::Replacement> v(port::company_functions().begin(), port::company_functions().end());
            v.insert(v.end(), port::game_functions().begin(), port::game_functions().end());
            return v;
        }();
        return all;
    }
    void on(const std::string& save, const std::function<void(FunctionTest&)>& work) {
        const Installed native([] { port::install_recipes(); port::install_restaurant(); port::install_city(); install_all(functions()); });
        ASSERT_NO_FATAL_FAILURE(load(save));
        on_guest([&] {
            FunctionTest test(native, functions());
            test.against_itself = std::getenv("PC2_AGAINST_ITSELF");
            work(test);
        });
    }
};

// Every step alone, each from the same state, and none of them may look right when nothing happens.
inline void compare_each(FunctionTest& test, const std::vector<Step>& steps, const std::function<void()>& prepare = {}, CompareOptions options = {}) {
    for (const Step& s : steps) { SCOPED_TRACE(test.describe(s)); test.compare({s}, prepare, options); }
}
inline Step does(guest::addr f, const void* self, std::vector<uint32_t> args = {}, Result r = Result::Nothing) { return {f, at(self), std::move(args), r}; }
inline std::function<void()> busy_companies(uint32_t seed) { return [seed] { employ_people(); vary_companies(seed); }; }
// How often the locks of the lists and of the heap were taken: the original's rating of a menu makes more lists than the native one.
inline const CompareOptions kRatesMenus{.ignore = {{0x579b04, 8}, {0x585798, 8}}};
// Also what the original's comparison functions use while the city sorts its police stations.
inline const CompareOptions kCityWorks{.ignore = {{0x579b04, 8}, {0x585798, 8}, {0x57df98, 20}, {0x57dfb8, 4}}};

// From now on the other function is called instead.
inline void put_in_place(guest::addr function, guest::addr other) {
    const uint32_t distance = other - (function + 5);
    guest::ref<uint8_t>(function) = 0xe9;
    std::memcpy(guest::ptr<uint8_t>(function + 1), &distance, 4);
}
// One of the original's streams whose data stays in memory. Both copies of the game have their own. Other streams are real files.
struct MemoryFile {
    static constexpr uint32_t kBytes = 8 << 20;
    static inline guest::addr stream = 0, data, used, write_at, read_at, real_read;
    MemoryFile() {
        if (stream) return;
        stream = guest::alloc(0x100);                   // looks like a stream: a table with the place of its state
        data = guest::alloc_pages(kBytes); used = guest::alloc(4); write_at = guest::alloc(4); read_at = guest::alloc(4);
        guest::ref<guest::addr>(stream) = guest::alloc(16);
        guest::ref<uint32_t>(guest::ref<guest::addr>(stream) + 4) = 0x10;
        // Nobody else writes files during these tests.
        put_in_place(0x54cc2b, guest::make_thunk("write to memory", [](guest::Call& c) {
            EXPECT_EQ(c.r.ecx, stream);
            uint32_t& at = guest::ref<uint32_t>(write_at);
            std::memcpy(guest::ptr(data + at), guest::ptr(c.args[0]), c.args[1]);
            at += c.args[1];
            guest::ref<uint32_t>(used) = std::max(guest::ref<uint32_t>(used), at);
            c.r.eax = c.r.ecx;
        }, 8));
        put_in_place(0x54d272, guest::make_thunk("place of writing", [](guest::Call& c) { c.r.eax = guest::ref<uint32_t>(write_at); }, 0));
        put_in_place(0x54d20a, guest::make_thunk("write there", [](guest::Call& c) { guest::ref<uint32_t>(write_at) = c.args[0]; c.r.eax = c.r.ecx; }, 4));
        put_in_place(0x54d2dc, guest::make_thunk("place of reading", [](guest::Call& c) { c.r.eax = guest::ref<uint32_t>(read_at); }, 0));
        real_read = guest::hook(0x54cbc1, "read from memory", [](guest::Call& c) {
            if (c.r.ecx != stream) { c.r.eax = guest::thiscall(real_read, c.r.ecx, {c.args[0], c.args[1]}); return; }
            std::memcpy(guest::ptr(c.args[0]), guest::ptr(data + guest::ref<uint32_t>(read_at)), c.args[1]);
            guest::ref<uint32_t>(read_at) += c.args[1];
            c.r.eax = c.r.ecx;
        }, 8, 5);
    }
};
} // namespace pc2::live
