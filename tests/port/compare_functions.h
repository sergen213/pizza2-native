#pragma once
// Runs lists of calls to the original's functions twice: as they are, and with native functions in their place. The native ones are
// called through src/port, exactly as original code will call them. Where they use other native parts, those are in place, too.
#include <algorithm>
#include <format>
#include <map>
#include <set>
#include <string>
#include <sys/mman.h>
#include <vector>
#include "compare.h"
#include "installed.h"
#include "port/bind.h"
#include "port/replacement.h"
#include "sim/lock.h"

extern "C" void __gcov_dump() __attribute__((weak));

namespace pc2::live {
enum class Result { Nothing, Whole, Byte, Float };      // what callers use of eax, or st(0)
struct Step {
    guest::addr function;
    guest::addr self;
    std::vector<uint32_t> args;
    Result result = Result::Whole;
    std::string name{};
};

// The threads of the game stand still while a comparison begins. In the copies the locks belong to the only thread, and nobody is busy.
class GameStandsStill {
public:
    GameStandsStill() { for (const uint32_t lock : kLocks) if (sim::Lock* l = at(lock)) l->enter(); }
    ~GameStandsStill() { for (size_t i = std::size(kLocks); i-- > 0;) if (sim::Lock* l = at(kLocks[i])) l->leave(); }
    static void forget_other_threads() {
        if (!Game::object()) return;
        for (const uint32_t busy : {0x24c, 0x250, 0x254}) guest::ref<int32_t>(Game::object() + busy) = 0;
        guest::ref<int32_t>(guest::ref<guest::addr>(Game::object() + 0x90) + 0x38) = 0;     // the round of the computer players
    }
private:
    static constexpr uint32_t kLocks[] = {0x23c, 0x240, 0x244, 0x248};     // in the order in which the game takes them
    static sim::Lock* at(uint32_t offset) { return Game::object() ? guest::ptr<sim::Lock>(guest::ref<guest::addr>(Game::object() + offset)) : nullptr; }
};

class FunctionTest {
public:
    FunctionTest(const Installed& native, std::span<const port::Replacement> functions) : native_(native), functions_(functions) {}
    bool against_itself = false;                        // to see whether a test is sound: the original has to equal itself
    static void run(const Step& s, uint32_t* result) {
        const uint32_t eax = call(s);
        if (s.result == Result::Float) { const double v = port::take_float(); std::memcpy(result, &v, sizeof v); }
        else if (s.result != Result::Nothing) *result = s.result == Result::Byte ? eax & 0xff : eax;
    }
    // Compares all results and all memory after the steps. prepare runs in both copies first.
    void compare(const std::vector<Step>& steps, const std::function<void()>& prepare = {}, CompareOptions options = {}) {
        const uint32_t bytes = uint32_t(8 * steps.size() + 8);
        const guest::addr results = guest::alloc(bytes);
        void* const seen = mmap(nullptr, bytes, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);    // for this process
        const auto play = [&](bool native) {
            GameStandsStill::forget_other_threads();
            if (native) native_.use();
            if (prepare) prepare();
            for (size_t i = 0; i < steps.size(); ++i) run(steps[i], guest::ptr<uint32_t>(results + uint32_t(8 * i)));
            if (native) std::memcpy(seen, guest::ptr(results), bytes);
            if (native && __gcov_dump) __gcov_dump();       // a build that measures coverage: the copy is killed afterwards
            return 0u;
        };
        native_.ignore_scratch(options);
        const GameStandsStill lock;
        const Comparison c = live::compare([&] { return play(false); }, [&] { return play(!against_itself); }, options);
        EXPECT_TRUE(c) << describe(steps[0]) << ": " << c;
        for (const Difference& d : c.differences)
            if (d.at >= results && d.at < results + 8 * steps.size()) ADD_FAILURE() << "result of step " << (d.at - results) / 8 << ": " << describe(steps[(d.at - results) / 8]);
        for (size_t i = 0; i < steps.size(); ++i) {
            uint64_t v;
            std::memcpy(&v, static_cast<const char*>(seen) + 8 * i, sizeof v);
            if (steps[i].result != Result::Nothing) answers_[steps[i].function].insert(v);
        }
        munmap(seen, bytes);
        guest::free(results);
    }
    // Without the fields that the original demonstrably never sets: see unset_fields().
    CompareOptions without_unset_fields(const std::vector<Step>& steps, const std::function<void()>& prepare, const std::vector<InnerFunction>& inner) const {
        const GameStandsStill lock;
        return {.ignore = unset_fields([&] {
            GameStandsStill::forget_other_threads();
            if (prepare) prepare();
            for (const Step& s : steps) { uint32_t result[2]; run(s, result); }
            return 0u;
        }, inner)};
    }
    // A question that always got the same answer proves little.
    void expect_different_answers(std::initializer_list<guest::addr> except = {}) const {
        for (const auto& [function, answers] : answers_) {
            if (std::ranges::find(except, function) == except.end()) { EXPECT_GT(answers.size(), 1u) << describe({function, 0, {}}); }
        }
    }
    // The same steps must not look equal when the native function does nothing.
    void expect_effect(const std::vector<Step>& steps, const std::function<void()>& prepare = {}) const {
        const guest::addr results = guest::alloc(8 * steps.size() + 8);
        const GameStandsStill lock;
        const Comparison c = live::compare([&] {
            GameStandsStill::forget_other_threads();
            if (prepare) prepare();
            for (size_t i = 0; i < steps.size(); ++i) run(steps[i], guest::ptr<uint32_t>(results + uint32_t(8 * i)));
            return 0u;
        }, [&] { GameStandsStill::forget_other_threads(); if (prepare) prepare(); return 0u; });
        EXPECT_EQ(c.outcome, Comparison::Outcome::Different) << describe(steps[0]);
        guest::free(results);
    }
    std::string describe(const Step& s) const {
        std::string out = s.name;
        for (const port::Replacement& f : functions_) if (f.function == s.function) out += f.name;
        out += std::format(" {:#x}({:#x}", s.function, s.self);
        for (const uint32_t a : s.args) out += std::format(", {:#x}", a);
        return out + ")";
    }
private:
    static uint32_t call(const Step& s) {
        const std::vector<uint32_t>& a = s.args;
        switch (a.size()) {
        case 0: return guest::thiscall(s.function, s.self);
        case 1: return guest::thiscall(s.function, s.self, {a[0]});
        case 2: return guest::thiscall(s.function, s.self, {a[0], a[1]});
        case 3: return guest::thiscall(s.function, s.self, {a[0], a[1], a[2]});
        case 4: return guest::thiscall(s.function, s.self, {a[0], a[1], a[2], a[3]});
        case 5: return guest::thiscall(s.function, s.self, {a[0], a[1], a[2], a[3], a[4]});
        case 6: return guest::thiscall(s.function, s.self, {a[0], a[1], a[2], a[3], a[4], a[5]});
        default: return guest::thiscall(s.function, s.self, {a[0], a[1], a[2], a[3], a[4], a[5], a[6]});
        }
    }
    const Installed& native_;
    std::span<const port::Replacement> functions_;
    std::map<guest::addr, std::set<uint64_t>> answers_;
};
} // namespace pc2::live
