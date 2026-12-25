// The rows of tabs over the pages of recipes, statistics and options: which page a button opens, and what else changes.
// The pages themselves are only written down.
#include "views.h"
#include "sim/player.h"

namespace pc2::live {
namespace {
struct Tabs : ViewCompare, testing::WithParamInterface<uint32_t> {
    template <uint32_t Function> static void written_down(guest::Call& c) {
        constexpr bool kOpensPage = Function == 0x484c50 || Function == 0x484de0 || Function == 0x484f60;
        record(Function);
        c.r.eax = kOpensPage ? 0x7000'0000 + Function : 0;  // no window has this number
    }
};
} // namespace

TEST_P(Tabs, EveryButton) {
    start("third-quarter.piz");
    for (int32_t variant = 0; variant < 4; ++variant) {
        same(std::format("variant {}", variant), [=] {
            // In the copies, because native functions have been installed there.
            replace(0x4cfc80, written_down<0x4cfc80>, 0);
            replace(0x4d0040, written_down<0x4d0040>, 0);
            replace(0x4d01c0, written_down<0x4d01c0>, 0);
            replace(0x484c50, written_down<0x484c50>, 0);
            replace(0x484de0, written_down<0x484de0>, 0);
            replace(0x484f60, written_down<0x484f60>, 0);
            replace(0x482f10, written_down<0x482f10>, 0);
            sim::Game& g = sim::game();
            sim::Goals& goals = *g.player(0)->tasks();
            goals.is_over() = variant == 1;
            goals.tutorial_step() = 5 - (variant == 2); // at 5 it waits for the page that makes a recipe
            guest::ref<uint8_t>(0x57c5e4) = uint8_t(variant % 2);   // an ingredient is on the pointer
            g.tabs() = g.main_window();
            method(0x482f40, 1);
            for (int32_t view = 1; view < 7; ++view) for (uint32_t note = 0; note < 36; ++note) for (int32_t id = 998; id < 1032; ++id) {
                if (note != uint32_t(gui::Note::Button) && id > 1000) break;
                g.view() = view;
                g.page_number(view) = view * 10;
                guest::call(GetParam(), {guest::to_guest(g.tabs().get()), uint32_t(id), note, 0});
                for (int32_t v = 0; v < 8; ++v) record(uint32_t(g.page_number(v))), record(uint32_t(g.last_page_number(v)));
                record(guest::ref<uint8_t>(0x57c5e5));  // the pointer is over the tabs
                record(uint32_t(goals.tutorial_step()));
            }
        });
    }
}
INSTANTIATE_TEST_SUITE_P(Rows, Tabs, testing::Values(0x4d14d0u, 0x4d1830u, 0x4d19d0u),
                         [](const auto& p) { return std::string(p.param == 0x4d14d0 ? "Recipes" : p.param == 0x4d1830 ? "Statistics" : "Options"); });
} // namespace pc2::live
