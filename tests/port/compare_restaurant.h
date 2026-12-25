#pragma once
// Runs functions of the original at their addresses, once as they are and once with the native ones installed over them, and
// compares every result and all memory. So the arguments and results on the way through src/port are tested as well.
#include "installed.h"
#include <algorithm>
#include <bit>
#include <cstring>
#include <format>
#include <random>
#include <sys/mman.h>
#include <thread>
#include "port/bind.h"
#include "port/port.h"
#include "sim/host.h"
#include "sim/influence.h"
#include "sim/restaurant.h"

namespace pc2::live {
class RestaurantCompare : public Compare, public testing::WithParamInterface<const char*> {
public:
    static constexpr uint32_t kMostResults = 400'000, kLabel = 60;
    static inline guest::addr results;                  // one after the other, in guest memory, so that compare() sees them
    static inline char (*labels)[kLabel];               // shared with the copies
    static inline uint32_t used;

    void load_save() {
        ASSERT_NO_FATAL_FAILURE(load(GetParam()));
        if (IsSkipped()) return;
        static const Installed others(port::install_recipes);   // native code calls these parts, but both copies run the original
        results = guest::alloc_pages(kMostResults * 4);
        labels = static_cast<char (*)[kLabel]>(mmap(nullptr, size_t(kMostResults) * kLabel, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0));
    }
    static sim::Game& game_object() { return guest::ref<sim::Game>(Game::object()); }
    static std::vector<sim::Restaurant*> restaurants() {
        std::vector<sim::Restaurant*> all;
        for (int c = 0; c < sim::kCompanies; ++c)
            if (sim::Company* const company = game_object().company_or_none(c))
                for (int i = 0; i < company->restaurants().count; ++i) all.push_back(company->restaurants().at<sim::Restaurant>(i));
        return all;
    }
    // How often two locks were taken, the one of the lists and the one of the heap: to rate the menu the original asks for
    // every pizza's price rating twice, and each time that makes and deletes lists.
    static inline const CompareOptions kRatesMenu{.ignore = {{0x579b04, 8}, {0x585798, 8}}};
    static uint32_t at(const void* p) { return guest::to_guest(p); }

    // Results that differ are reported with their label.
    template <class... A> static void note(uint32_t result, std::format_string<A...> label, A&&... args) {
        const uint32_t i = used++;
        if (i >= kMostResults) std::abort();
        *std::format_to_n(labels[i], kLabel - 1, label, std::forward<A>(args)...).out = 0;
        guest::ref<uint32_t>(results + i * 4) = result;
    }
    template <class... A> static void note(double result, std::format_string<A...> label, A&&... args) {
        const uint64_t b = std::bit_cast<uint64_t>(result);
        note(uint32_t(b), label, std::forward<A>(args)...);
        note(uint32_t(b >> 32), label, std::forward<A>(args)...);
    }
    static uint32_t call(guest::addr function, const void* self, std::initializer_list<uint32_t> args = {}) { return guest::thiscall(function, at(self), args); }
    static double call_float(guest::addr function, const void* self, std::initializer_list<uint32_t> args = {}) { guest::thiscall(function, at(self), args); return port::take_float(); }

    // Runs work with the original's functions and with the native ones. Call it on a guest thread. at_least: results that work
    // has to note, a guard against empty loops.
    static void check(const char* what, uint32_t at_least, const std::function<void()>& work, CompareOptions options = {}) {
        for (const auto* const m : {&port::map_ports(), static_cast<port::MapPorts*>(&sim::map_ports())}) // memory of native maps only
            options.ignore.insert(options.ignore.end(), {{m->scratch(), m->kScratchBytes}, {m->stream_buffer(), 1u << 16}});
        ArchiveLocks::ignore(options);                                  // the pages about a restaurant load pictures
        const auto run = [&work] {
            used = 0;
            work();
            note(uint32_t(ArchiveLocks::are_free()), "every lock of the archives was left");
            return used;
        };
        std::memset(labels, 0, size_t(kMostResults) * kLabel);
        // While this thread holds the locks no other can hold one at the moment of the fork and block the copies for ever.
        std::vector<sim::Lock*> locks;
        for (const uint32_t offset : {0x23cu, 0x240u, 0x244u, 0x248u}) locks.push_back(guest::ptr<sim::Lock>(game_object().field<uint32_t>(offset)));
        // The same for the clock, the computer players and the figures at work: stop_planning() and enlarge() wait for them.
        const auto busy = [] {
            sim::Game& g = game_object();
            return g.field<int32_t>(0x24c) || g.field<int32_t>(0x250) || g.field<int32_t>(0x254) || guest::ref<int32_t>(g.field<uint32_t>(0x90) + 0x38);
        };
        for (;;) {
            for (sim::Lock* const l : locks) l->enter();
            if (!busy()) break;
            for (sim::Lock* const l : locks) l->leave();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        const Comparison c = compare(run, [&] { port::install_restaurant(); return run(); }, options);
        for (sim::Lock* const l : locks) l->leave();
        EXPECT_TRUE(c) << what << ": " << c;
        EXPECT_GE(c.original_result, at_least + 1) << what;
        if (c.outcome == Comparison::Outcome::OriginalFailed || c.outcome == Comparison::Outcome::NativeFailed) {
            uint32_t last = 0;
            while (last + 1 < kMostResults && labels[last + 1][0]) ++last;
            ADD_FAILURE() << what << " got as far as result " << last << ": " << labels[last];
        }
        for (const Difference& d : c.differences)
            if (d.at >= results && d.at < results + kMostResults * 4) ADD_FAILURE() << what << ": " << labels[(d.at - results) / 4] << ": " << int(d.original) << " and " << int(d.native);
    }
};

struct Dice {
    std::mt19937 engine;
    int operator()(int low, int high) { return low + int(engine() % uint32_t(high - low + 1)); }
    float amount() { return float((*this)(-2'000'000, 9'000'000)) / 128.0f / 3.0f; }
};
// Every state is as possible in a game, though more extreme than usual.
inline void shake(sim::Restaurant& r, sim::Game& g, Dice& dice) {
    using namespace sim;
    Company& c = *g.company_or_none(r.company());
    Player& p = *g.player(c.player());
    g.clock().hour = uint8_t(dice(0, 23));
    g.clock().shown_quarter = uint8_t(dice(0, 3));
    g.clock().days = uint16_t(dice(0, 130));
    p.born_talents()[int(Talent::Expert)] = dice(0, 4); p.learned_talents()[int(Talent::Expert)] = dice(0, 3);
    Player& first = *g.player(0);
    Missions& m = *first.missions();
    for (int32_t* v : {&m.fast_ovens(), &m.slow_ovens()}) *v = std::max(dice(-6, 5), 0);
    m.better_layout() = dice(0, 1); m.worse_layout() = dice(0, 1);
    first.tasks()->kind(dice(0, 2)) = dice(0, 3) ? 1 : Player::Tasks::kFurnishedRoom;
    c.guard_level() = dice(0, 3);

    r.stars() = dice(0, 5); r.music() = dice(-1, 8); r.victims() = std::max(dice(-5, 3), 0);
    r.style_of_room() = dice(0, 4); r.flooring() = dice(0, 4); r.size() = dice(0, 2);
    r.haggling() = dice(-100, 100); r.courtesy() = dice(-100, 100); r.staff_pressure() = dice(-100, 100);
    for (int h = 0; h < 24; ++h) r.open_hours()[h] = uint8_t(dice(0, 3) != 0);
    r.menu_rated() = r.room_rated() = 0;

    const bool other_types = dice(0, 1);
    for (int i = 0; i < r.furniture().count; ++i) {
        Furniture& f = *r.furniture().at<Furniture>(i);
        f.condition() = dice(0, 100);
        f.taken_by() = dice(0, 2) ? 0 : 1;
        if (other_types && !dice(0, 4)) { f.type() = dice(0, g.furniture_types().count - 1); f.variant() = dice(0, 1); }
    }
    r.manager() = nullptr;
    for (int i = 0; i < r.staff().count; ++i) {
        Shift& s = *r.staff().at<Shift>(i);
        s.slot = dice(-1, 7);
        Employee& e = *s.employee;
        e.base_skill() = dice(0, 100); e.base_speed() = dice(0, 100); e.motivation() = dice(0, 100); e.base_health() = dice(0, 100);
        e.age() = dice(17, 70); e.profession() = Profession(dice(0, 3)); e.wage() = dice(10, 500);
        if (dice(0, 3)) r.manager() = &e;
    }
    for (int i = 0; i < r.stocks().count; ++i) {
        Stock& s = *r.stocks().at<Stock>(i);
        s.grams = dice(0, 200'000); s.freshness = dice(-30, 150); s.fresh_when_bought = dice(0, 1000); s.keeping = dice(0, 1000);
        s.price = float(dice(1, 300)) / 100; s.delivered = dice(0, 2) != 0;
    }
    if (Building* const b = r.building().get()) {
        if (b->influence()) b->influence()->medals() = dice(0, 600);
        for (int i = 0; i < b->visitors().count; ++i) {
            Person* const person = g.people().at<Person>(int32_t(b->visitors().find(i)));
            constexpr int kRoles[] = {0x0d, 0x0f, 0x11, 0x13, 0x14, 0x16, 0x17, 0x1a, 0x1b, 0x1c, 0x1d, 0x21, 7};
            if (person) person->role() = Role(kRoles[dice(0, 12)]);
        }
    }
    for (int s = 0; s < kSlots; ++s) {
        SlotReport& report = r.reports()[s];
        report.steps = int16_t(dice(0, 3) ? dice(1, 144) : 0);
        report.guests = int16_t(dice(0, 90));
        report.pressure = dice(-3000, 3000);
        for (int j = 0; j < 4; ++j) { report.present[j] = int16_t(dice(0, 3) ? dice(1, 144) : 0); report.idle[j] = int16_t(dice(0, 150)); }
    }
}

// In every file with tests, which has to name its own suite.
#define COMPARE_IN_SAVES(suite) \
    INSTANTIATE_TEST_SUITE_P(Saves, suite, testing::Values("one-restaurant.piz", "staff-and-chair.piz", "third-quarter.piz", "campaign-london.piz"), \
                             [](const auto& info) { std::string s = info.param; s.resize(s.find('.')); std::ranges::replace(s, '-', '_'); return s; })
} // namespace pc2::live
