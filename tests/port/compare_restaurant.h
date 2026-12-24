#pragma once
// Runs functions of the original at their addresses, once as they are and once with the native ones installed over them, and
// compares every result and all memory. So the arguments and results on the way through src/port are tested as well.
#include "compare.h"
#include <bit>
#include <cstring>
#include <format>
#include <sys/mman.h>
#include "port/bind.h"
#include "port/port.h"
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
        results = guest::alloc_pages(kMostResults * 4);
        labels = static_cast<char (*)[kLabel]>(mmap(nullptr, size_t(kMostResults) * kLabel, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0));
    }
    static sim::Game& game_object() { return guest::ref<sim::Game>(Game::object()); }
    static std::vector<sim::Restaurant*> restaurants() {
        std::vector<sim::Restaurant*> all;
        for (int c = 0; c < sim::kCompanies; ++c)
            if (sim::Company* const company = game_object().company(c))
                for (int i = 0; i < company->restaurants().count; ++i) all.push_back(company->restaurants().at<sim::Restaurant>(i));
        return all;
    }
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
    static void check(const char* what, uint32_t at_least, const std::function<void()>& work, const CompareOptions& options = {}) {
        const auto run = [&work] { used = 0; work(); return used; };
        const Comparison c = compare(run, [&] { port::install_restaurant(); return run(); }, options);
        EXPECT_TRUE(c) << what << ": " << c;
        EXPECT_GE(c.original_result, at_least) << what;
        for (const Difference& d : c.differences)
            if (d.at >= results && d.at < results + kMostResults * 4) ADD_FAILURE() << what << ": " << labels[(d.at - results) / 4] << ": " << int(d.original) << " and " << int(d.native);
    }
};
} // namespace pc2::live
