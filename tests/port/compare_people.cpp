#include "compare_functions.h"
#include "coverage.h"
#include "installed.h"
#include <csignal>
#include <cstring>
#include <fstream>
#include <print>
#include <random>
#include <sys/mman.h>
#include <ucontext.h>
#include "game/internal.h"
#include "port/port.h"
#include "sim/host.h"
#include "sim/people_ports.h"

using namespace pc2;
using namespace pc2::live;
using namespace pc2::sim;
namespace {
using guest::addr, guest::ref, guest::thiscall;

int number(const char* name, int otherwise) { const char* const v = std::getenv(name); return v ? std::atoi(v) : otherwise; }

constexpr addr kTimeGetTime = 0x55c294, kGameObject = 0x57c670, kIso = 0x57c5cc;
uint32_t g_now;
uint32_t test_time() { return g_now; }

// Known to differ and without meaning.
constexpr addr kNeverRead = 0x57c610;     // the original counts strokes in fights here; nothing reads it
constexpr addr kMovementScratch = 0x580a58; // time of the last movement; only the moving function itself reads it
// How often these locks were taken: to rate a menu the original asks for every price twice, and makes and deletes lists each time.
constexpr addr kListLockCount = 0x579b04, kHeapLockCount = 0x585798;
constexpr addr kPlanScratch = 0x580ac8;   // the eight places of a day plan while it is made

// What is heard depends on how far the last sounds have been played, and that on the real time. In the copies the sound functions
// only take notes, which become part of the result.
uint32_t g_heard;
template <uint32_t Function, uint32_t Arguments> void take_note(guest::Call& c) {
    for (uint32_t i = 0; i < Arguments; ++i) g_heard = (g_heard ^ Function ^ c.args[i]) * 16'777'619;
}
template <uint32_t Function, uint32_t Arguments> void mute() {
    const uint32_t distance = guest::make_thunk("sound", take_note<Function, Arguments>, Arguments * 4) - (Function + 5);
    ref<uint8_t>(Function) = 0xe9;
    std::memcpy(guest::ptr<uint8_t>(Function + 1), &distance, 4);
}
void mute_all() {
    mute<0x548210, 2>();        // in a restaurant
    mute<0x5482e0, 1>();        // in the city
    mute<0x548300, 1>();        // in the city, when it is shown
    mute<0x548480, 1>();        // doorbell
    mute<0x5499f0, 3>();        // speech
    mute<0x549970, 4>();        // speech in a restaurant
    mute<0x548780, 2>();        // background noise
}
CompareOptions options() {
    CompareOptions o;
    o.ignore = {{kNeverRead, 4}, {kPlanScratch, 8}, {kMovementScratch, 8}, {kListLockCount, 8}, {kHeapLockCount, 8}};
    o.timeout_ms = number("LIMIT", 60'000);
    return o;
}

class PeopleCompare : public Compare {
protected:
    static inline const Installed* people;
    void SetUp() override {
        Compare::SetUp();
        if (IsSkipped() || HasFatalFailure()) return;
        read_blocks();
        // People use the native maps, buildings, employees and recipes, so these belong to the native copy.
        people = new Installed([] { port::install_map(); port::install_recipes(); port::install_city(); port::install_restaurant(); port::install_people(); });
    }
    void TearDown() override {
        write_coverage();
        Compare::TearDown();
    }
    // The same work with the original's functions and with the native ones.
    static Comparison both(const std::function<uint32_t()>& work, uint32_t seed) {
        g_now = uint32_t(game::game_time_ns() / 1'000'000); // figures catch up on lost time, so it goes on from here
        begin_coverage();
        const Comparison c = people->compare([&] {
            constexpr uint8_t kJump = 0xe9;             // to a native function
            if (g_coverage && ref<uint8_t>(0x406e90) != kJump) watch_original_code();
            // Other threads may have announced work and wait for a lock. They are not in the copy, where the hourly work would wait for
            // them for ever.
            constexpr uint32_t kMainWorks = 0x24c, kRivalsWork = 0x250, kPeopleAct = 0x254;
            for (const uint32_t flag : {kMainWorks, kRivalsWork, kPeopleAct}) ref<int32_t>(ref<addr>(kGameObject) + flag) = 0;
            ref<addr>(kTimeGetTime) = guest::stdcall_thunk<test_time>("timeGetTime");
            game::stop_game_time(int64_t(g_now) * 1'000'000);
            host().random_state() = seed;
            mute_all();
            g_heard = 0;
            const uint32_t result = work();
            return result ^ g_heard;
        }, options());
        if (c) count_as_proven();
        return c;
    }
};

// Five steps make a second, as in the running game: figures move, then everybody acts. An hour lasts 37.5 seconds.
void step(int number, bool with_clock) {
    const addr game = ref<addr>(kGameObject);
    g_now += 200;
    game::stop_game_time(int64_t(g_now) * 1'000'000);
    thiscall(0x4ead00, ref<addr>(kIso));
    thiscall(0x488c00, game);
    if (!with_clock || (number + 1) % 187) return;
    Clock& clock = sim::game().clock();
    clock.hour = uint8_t((clock.hour + 1) % 24);
    thiscall(0x486590, game); // the hourly work
}
// Trouble. What rarely or never happens in the saved games is arranged with the game's own functions, as its windows, its computer
// players and its cities do. Both copies get the same events: they depend only on the seed and on what both have in common.
class Trouble {
public:
    explicit Trouble(uint32_t seed) : dice_(seed) {
        for (int i = 0; i < kCompanies; ++i) {
            Company* const c = g_.company_or_none(i);
            if (!c) continue;
            for (int k = 0; k < c->restaurants().count; ++k) if (Restaurant* const r = c->restaurants().at<Restaurant>(k)) restaurants_.push_back(r);
        }
    }
    bool possible() const { return !restaurants_.empty(); }
    void happen() {
        Restaurant& r = *restaurants_[size_t(roll(0, int(restaurants_.size()) - 1))];
        g_.shown_restaurant() = roll(0, 3) ? &r : nullptr; // whoever is looked at makes noise
        switch (roll(0, 24)) {
        case 0: case 1: case 2: case 3: return gang(r);
        case 4: case 5: return parcel(r);
        case 6: return send(0x50be60, near(create(Role::Punk), r), {at(r), uint32_t(roll(0, 1) ? Job::Harass : Job::PlantBomb)});
        case 7: case 8: return void(thiscall(0x4da000, at(g_.played_city()), {at(r)})); // the police come for the gangsters
        case 9: return void(thiscall(0x4d9ef0, at(g_.played_city()), {at(r)}));       // ... or for everybody
        case 10: case 11: return vermin(r);
        case 12: return void(thiscall(0x4d5250, at(g_.played_city()), {uint32_t(roll(1, 2)), at(r)})); // exterminator
        case 13: return official(r);
        case 14: return void(thiscall(0x4d54a0, at(g_.played_city()), {at(r)}));      // flyer boy
        case 15: return explosion();
        case 16: return guests();
        case 17: return staff(r);
        case 18: return store(r);
        case 19: return fighters();
        case 20: return raid_on_headquarters(r);
        case 21: return infestation(r);
        case 22: return deliveries();
        case 23: return confusion(r);
        default: return telephones();
        }
    }
private:
    sim::Game& g_ = sim::game();
    std::mt19937 dice_;
    std::vector<Restaurant*> restaurants_;

    static uint32_t at(const Object& o) { return guest::to_guest(&o); }
    int roll(int low, int high) { return low + int(dice_() % uint32_t(high - low + 1)); }
    Building* any_building() { return guest::ptr<Building>(thiscall(0x4d74c0, at(g_.played_city()), {0, 0, 0})); }
    Building& headquarters(Company& c) { // a new one after an explosion
        if (!c.headquarters()) {
            c.headquarters() = any_building();
            c.headquarters()->company() = c.number();
        }
        return *c.headquarters();
    }
    void send(addr function, Person& p, std::initializer_list<uint32_t> args) { thiscall(function, at(p), args); }
    Person& create(Role role) {
        const addr p = thiscall(0x504610, guest::call(0x54e221, {0x16c}), {uint32_t(role), uint32_t(g_.current_city()), 0, 0, ~0u});
        std::strcpy(guest::ptr<char>(p + 4), "Somebody");
        thiscall(0x482790, ref<addr>(kGameObject), {p});
        return ref<Person>(p);
    }
    Person& near(Person& p, Restaurant& r) {
        Building& b = roll(0, 2) ? *r.building() : *any_building();
        thiscall(0x50e730, at(p), {at(b), 0});
        return p;
    }
    Company& rival(Restaurant& r) {
        std::vector<Company*> all;
        for (int i = 0; i < kCompanies; ++i) if (Company* const c = g_.company_or_none(i); c && i != r.company()) all.push_back(c);
        return all.empty() ? *g_.company_or_none(r.company()) : *all[size_t(roll(0, int(all.size()) - 1))];
    }
    Person& member(Company& c, Role role) {
        Person& p = create(role);
        thiscall(0x50e730, at(p), {at(headquarters(c)), 1});
        thiscall(0x4e2080, at(c), {uint32_t(p.id()), uint32_t(role)});
        return p;
    }
    void gang(Restaurant& r) {
        Company& c = rival(r);
        c.guard_level() = roll(1, 3); c.gangster_level() = roll(1, 3); c.thug_level() = roll(1, 3);
        for (int n = roll(1, 3); n; --n) switch (roll(0, 8)) {
        case 0: case 1: send(0x50bed0, near(member(c, Role::Thug), r), {at(r), uint32_t(roll(0, 1) ? Job::SmashFurniture : Job::FrightenGuests)}); break;
        case 2: case 3: send(0x50be90, near(member(c, Role::Thug), r), {at(r), uint32_t(Job::BeatUp), uint32_t(employee_in(r))}); break;
        case 4: send(0x50bed0, near(member(c, Role::Gangster), r), {at(r), uint32_t(roll(0, 1) ? Job::DemandProtectionMoney : Job::FrightenGuests)}); break;
        case 5: send(0x50bf00, near(member(c, Role::Gangster), r), {at(r)}); break;
        case 6: {
            Person& p = near(member(c, Role::Gangster), r);
            p.partner() = employee_in(r);
            send(0x50bed0, p, {at(r), uint32_t(Job::Abduct)});
            break;
        }
        default: send(0x50bed0, near(member(*g_.company_or_none(r.company()), Role::Guard), r), {at(r), uint32_t(Job::Protect)});
        }
    }
    // Couriers with bombs meet the guards of a company in front of its headquarters.
    void raid_on_headquarters(Restaurant& r) {
        Company& owner = *g_.company_or_none(r.company());
        for (int n = roll(1, 3); n; --n) member(owner, roll(0, 1) ? Role::Guard : Role::Gangster);
        for (int n = roll(1, 3); n; --n) {
            Person& p = member(rival(r), roll(0, 1) ? Role::Courier : Role::Gangster); // gangsters fight in the street
            thiscall(0x50e730, at(p), {at(*any_building()), 0});
            send(0x50be30, p, {at(headquarters(owner))});
        }
    }
    void telephones() { // errand boys deliver, and who is at home gets hungry
        for (int i = 0; i < g_.people().count; ++i) {
            Person* const p = person(i);
            if (!p) continue;
            if (p->is(Role::ErrandBoy)) g_.staff().at<Employee>(p->employee())->duty() = Duty::AnswerPhone;
            else if (p->is_guest() && p->hidden() && !p->inside() && !p->is_dead() && !p->is(State::WaitingForCourier)) p->countdown() = 1;
        }
    }
    int32_t employee_in(Restaurant& r) {
        std::vector<int32_t> ids;
        List& inside = r.building()->visitors();
        for (int i = 0; i < inside.count; ++i)
            if (Person* const p = person(int32_t(inside.find(i))); p && p->employee() != -1) ids.push_back(p->id());
        return ids.empty() ? -1 : ids[size_t(roll(0, int(ids.size()) - 1))];
    }
    void parcel(Restaurant& r) {
        Company& c = rival(r);
        Person& p = near(member(c, Role::Courier), r);
        constexpr Job kJobs[] = {Job::ReleaseRats, Job::ReleaseCockroaches, Job::ReleaseWoodworms, Job::PlantStinkBomb, Job::PlantFireBomb, Job::PlantFireBomb};
        Company& owner = *g_.company_or_none(r.company());
        switch (roll(0, 5)) {
        case 0: return send(0x50be30, p, {at(headquarters(owner))});
        case 1:
            if (owner.warehouses().count) return send(0x50be00, p, {at(*owner.warehouses().at<Warehouse>(roll(0, owner.warehouses().count - 1))->building())});
            [[fallthrough]];
        default: return send(0x50b680, p, {at(r), uint32_t(kJobs[roll(0, 5)])});
        }
    }
    void vermin(Restaurant& r) {
        const addr node = thiscall(0x4f50d0, at(*r.map()), {0, 0, 0});
        if (!node) return;
        const addr p = thiscall(0x4d50a0, at(g_.played_city()), {uint32_t(roll(int(Role::Rat), int(Role::Woodworm))), at(r)});
        thiscall(0x505e60, p, {0, node});
        thiscall(0x50e890, p, {uint32_t(State::Arrived)});
    }
    void infestation(Restaurant& r) { // the exterminator is there at once
        for (int n = roll(2, 5); n; --n) vermin(r);
        constexpr Job kHunts[] = {Job::HuntVermin, Job{1}};
        Person& p = create(Role::Exterminator);
        thiscall(0x50e730, at(p), {at(*r.building()), 0});
        send(0x507e20, p, {uint32_t(Errand::Visit), at(*r.building())});
        send(0x50e850, p, {uint32_t(kHunts[roll(0, 1)])});
    }
    void confusion(Restaurant& r) { // somebody inside is in a state that his role does not know
        constexpr State kForeign[] = {State::WaitingForCourier, State::AmbushOutside};
        for (int i = roll(0, g_.people().count - 1); i < g_.people().count; ++i) {
            Person* const p = person(i);
            if (!p || p->map() != r.map() || !p->figure() || p->is_dead() || !(p->is_walking() || p->is(State::Deciding))) continue;
            send(0x50e890, *p, {uint32_t(kForeign[roll(0, 1)])});
            if (roll(0, 2) == 0) return;
        }
    }
    void deliveries() { // errand boys in the street stand before the door of somebody who waits for a pizza
        for (int i = 0; i < g_.people().count; ++i) {
            Person* const p = person(i);
            if (!p || !p->is(Role::ErrandBoy) || p->inside() || p->hidden() || p->is_dead()) continue;
            for (int k = roll(0, g_.people().count - 1); k < g_.people().count; ++k) {
                Person* const guest = person(k);
                if (!guest || !guest->is_guest() || !guest->hidden() || !guest->building() || guest->inside() || guest->is_dead()) continue;
                send(0x50e890, *guest, {uint32_t(State::WaitingForCourier)});
                p->partner() = guest->id();
                thiscall(0x50e730, at(*p), {at(*guest->building()), 0});
                send(0x507e20, *p, {uint32_t(Errand::HandOverPizza), at(*guest->building())});
                break;
            }
        }
    }
    void official(Restaurant& r) {
        const Role role = roll(0, 2) ? Role::Official : Role::Mayor;
        Person& p = near(create(role), r);
        if (role == Role::Mayor) return send(0x50be60, p, {at(r), uint32_t(Job::None)});
        send(0x50b5e0, p, {at(r), uint32_t(roll(0, 2)), uint32_t(rival(r).number()), uint32_t(roll(0, 1))});
    }
    void explosion() {
        const int kind = roll(0, 2);
        Company* c = nullptr;
        while (!c) c = g_.company_or_none(roll(0, kCompanies - 1));
        Building* b = any_building();
        if (kind == 1 && c->warehouses().count) b = c->warehouses().at<Warehouse>(roll(0, c->warehouses().count - 1))->building().get();
        else if (b->company() != -1 || g_.restaurant_in(*b)) return;
        thiscall(0x4d5160, at(g_.played_city()), {kind == 1 && b->company() != -1 ? 3u : 1u, uint32_t(Role::Explosion), at(*b)});
    }
    void guests() {
        const Role special[] = {Role::FatMan, Role::Celebrity, Role::CelebrityGuest};
        if (!roll(0, 2)) {
            Restaurant& r = *restaurants_[size_t(roll(0, int(restaurants_.size()) - 1))];
            return send(0x507e20, near(create(special[roll(0, 2)]), r), {uint32_t(Errand::Visit), at(*r.building())});
        }
        const int what = roll(0, 2);
        for (int i = 0; i < g_.people().count; ++i) {
            Person* const p = person(i);
            if (!p || !p->is_guest() || p->is_dead() || roll(0, 3)) continue;
            if (what == 0) thiscall(0x50e4e0, at(*p));
            else if (what == 1) thiscall(0x50e520, at(*p));
            else if (!p->inside() && !p->is(State::WaitingForCourier)) { p->countdown() = 1; } // hungry at once
        }
    }
    void staff(Restaurant& r) {
        const int32_t id = employee_in(r);
        if (id == -1) return;
        Person& p = *person(id);
        Employee& e = *g_.staff().at<Employee>(p.employee());
        switch (roll(0, 3)) {
        case 0: thiscall(0x4d4120, at(e), {uint32_t(roll(0, 40))}); break;
        case 1: thiscall(0x4d4150, at(e), {uint32_t(roll(1, 40))}); break;
        case 2: p.sent_away() = true; break;
        default: r.sold_out_told() = roll(0, 1); break;
        }
    }
    void store(Restaurant& r) {
        for (int i = 0; i < r.stocks().count; ++i) if (Stock* const s = r.stock(i); s && roll(0, 1)) s->grams = 0;
        if (!roll(0, 3)) r.pending_change() = !r.pending_change();
    }
    void fighters() {
        for (int i = 0; i < g_.people().count; ++i)
            if (Person* const p = person(i); p && p->is_fighter() && p->figure()) p->health() = roll(1, 60);
    }
};
uint32_t play(int steps, uint32_t seed, bool with_clock, bool with_trouble) {
    Trouble trouble(seed);
    for (int i = 0; i < steps; ++i) {
        if (with_trouble && i % 25 == 0 && trouble.possible()) trouble.happen();
        step(i, with_clock);
    }
    return host().random_state();
}
} // namespace

struct Answers {
    uint32_t value = 2166136261u;
    template <class T> Answers& operator<<(const T& v) {
        for (const uint8_t b : std::bit_cast<std::array<uint8_t, sizeof v>>(v)) value = (value ^ b) * 16777619;
        return *this;
    }
};
struct PeopleLive : PeopleCompare, testing::WithParamInterface<const char*> {
    static void live_and_compare(int steps, int seeds, bool with_clock, bool with_trouble) {
        steps = number("STEPS", steps);
        const int first = number("FIRST", 1);
        seeds = number("SEEDS", seeds);
        int survived = 0;
        for (int seed = first; seed < first + seeds; ++seed) {
            const auto run = [&](int n) { return both([&] { return play(n, uint32_t(seed), with_clock, with_trouble); }, uint32_t(seed)); };
            Comparison c = run(steps);
            survived += c.outcome != Comparison::Outcome::OriginalFailed;
            if (c || c.outcome == Comparison::Outcome::OriginalFailed) continue;
            int same = 0, differs = steps; // the first step that differs says what to look at
            while (differs - same > 1) {
                const int middle = (same + differs) / 2;
                if (const Comparison m = run(middle)) same = middle; else { differs = middle; c = m; }
            }
            ADD_FAILURE() << "seed " << seed << ", step " << differs << ": " << c;
        }
        EXPECT_GE(survived * 2, seeds) << "the original seldom survives this";
    }
};
TEST_P(PeopleLive, EverybodyLives) {
    ASSERT_NO_FATAL_FAILURE(load(GetParam()));
    on_guest([] { live_and_compare(1500, 3, true, false); });
}
TEST_P(PeopleLive, EverybodyLivesInTrouble) {
    ASSERT_NO_FATAL_FAILURE(load(GetParam()));
    on_guest([] { live_and_compare(600, 10, true, true); });
}

// Functions that only windows, the player's building work and the calendar call: one after the other for everybody who is there.
uint32_t ask_everybody(uint32_t seed) {
    std::mt19937 dice(seed);
    sim::Game& g = sim::game();
    Answers answers;
    const auto each = [&](const auto& f) { for (int i = 0; i < g.people().count; ++i) if (Person* const p = person(i); p && !p->is_dead()) f(*p, guest::to_guest(p)); };
    each([&](Person& p, addr at) {
        answers << thiscall(0x505e00, at) << thiscall(0x50e7a0, at) << thiscall(0x50bba0, at) << thiscall(0x50e540, at);
        if (p.figure()) answers << thiscall(0x509e20, at);
        if (p.building()) answers << thiscall(0x50e200, at, {guest::to_guest(p.building().get())});
        if (g.staff().at<Employee>(p.employee())) answers << uint8_t(thiscall(0x50e550, at));
        thiscall(0x508040, at);
        thiscall(0x509240, at);
        thiscall(0x5086e0, at);
    });
    each([&](Person& p, addr at) { // furniture is put on three cells near him or on his way
        if (!p.inside() || !p.figure() || !p.map() || !p.map()->is_room()) return;
        Map& room = *p.map();
        WorkList cells(new_list());
        Node* const node = p.node();
        const int32_t behind = p.figure()->path().count, start = dice() % 3 && behind ? p.figure()->path().at(int32_t(dice() % uint32_t(behind)))->cell : node->cell;
        for (int32_t i = 0; i < 3; ++i) if (Cell* const c = room.cell(start + i); c->state && c->state->node != -1) cells->add(c);
        if (!cells->count) return;
        answers << uint8_t(thiscall(0x509cf0, at, {guest::to_guest(&*cells)})) << uint8_t(thiscall(0x509eb0, at, {guest::to_guest(&*cells)}));
        if (dice() % 4) return;
        for (int32_t i = 0; i < cells->count; ++i) cells->at<Cell>(i)->state->walkable = 0;
        thiscall(0x509c10, at);
    });
    each([&](Person& p, addr at) {
        if (p.is_guest() && !p.inside()) thiscall(0x506330, at, {~0u});     // a plan of the day
        if (p.is_guest() && !p.inside() && dice() % 8 == 0) thiscall(0x50e4e0, at);
        if (p.is_guest() && !p.inside() && dice() % 8 == 0) thiscall(0x50e520, at);
    });
    each([&](Person& p, addr at) {
        answers << thiscall(0x50dbd0, at);
        constexpr uint32_t kGaits[] = {0, 8, 0x10};
        if (dice() % 4 == 0) thiscall(0x50e4c0, at, {kGaits[dice() % 3]});
        if (dice() % 4 == 0) thiscall(0x509220, at);
        if (p.map() == sim::game().played_city().map() && dice() % 16 == 0) thiscall(0x508070, at); // the view moves to him
    });
    return answers.value ^ host().random_state();
}
TEST_P(PeopleLive, EverybodyIsAsked) {
    ASSERT_NO_FATAL_FAILURE(load(GetParam()));
    on_guest([] {
        int survived = 0;
        constexpr int kSeeds = 4;
        for (uint32_t seed = 1; seed <= kSeeds; ++seed) {
            const Comparison c = both([&] { play(int(seed) * 60, seed, true, seed % 2); return ask_everybody(seed) + play(50, seed, false, false); }, seed);
            if (c.outcome == Comparison::Outcome::OriginalFailed) continue;
            ++survived;
            EXPECT_TRUE(c) << "seed " << seed << ": " << c;
        }
        EXPECT_GE(survived, kSeeds / 2);
    });
}
INSTANTIATE_TEST_SUITE_P(Saves, PeopleLive, testing::Values("third-quarter.piz", "day-one-noon.piz", "campaign-london.piz", "one-restaurant.piz",
    "staff-and-chair.piz", "own-recipe.piz", "autosave-0.piz", "autosave-1.piz", "fresh-berlin.piz"),
    [](const auto& p) { std::string s = p.param; std::erase_if(s, [](char c) { return !std::isalnum(uint8_t(c)); }); return s; });
