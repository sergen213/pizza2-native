// The rows of tabs over the pages of recipes, statistics and options: which page a button opens, and what else changes.
#include "views.h"
#include "port/city_screen.h"
#include "sim/company.h"
#include "sim/player.h"

namespace pc2::live {
namespace {
struct Row { const char* name; guest::addr handler; sim::Window tabs; int32_t view; };
struct Tabs : ViewCompare, testing::WithParamInterface<Row> {
    static gui::Window& open(sim::Window kind) {
        const guest::addr room = words("");
        auto& w = guest::ref<gui::Window>(guest::call(port::window_functions()[size_t(kind)].builder, {room}));
        call(0x523d60, {guest::ref<uint32_t>(room)});
        return w;
    }
    // The pages are native in both copies: they read files in other portions than the original, which changes the places of everything in the heap.
    static void only_tabs_differ() {
        if (&mine() != records[0]) return;
        records[1] = records[0];
        part->use();
        for (const port::Replacement& f : port::city_screen_functions()) if (f.function == GetParam().handler) std::ranges::copy(f.expected, guest::ptr<uint8_t>(f.function));
    }
};
void PrintTo(const Row& r, std::ostream* o) { *o << r.name; }
} // namespace

TEST_P(Tabs, EveryButton) {
    start("third-quarter.piz");
    for (int32_t variant = 0; variant < 4; ++variant) {
        same(std::format("variant {}", variant), [=] {
            only_tabs_differ();
            const Row& row = GetParam();
            sim::Game& g = sim::game();
            sim::Goals& goals = *g.player(0)->tasks();
            goals.is_over() = variant == 1;
            goals.tutorial_step() = 5 - (variant == 2); // at 5 it waits for the page that makes a recipe
            guest::ref<uint8_t>(0x57c5e4) = uint8_t(variant % 2);   // an ingredient is on the pointer
            sim::Company& own = *g.company(g.own_company());
            g.shown_recipe() = own.contest_recipe() = own.recipes().at<sim::Recipe>(0);
            guest::ref<guest::addr>(0x57cda0) = own.contest_recipe().value; // the one that is edited
            own.contest_entry() = 0;
            g.view() = row.view;
            if (row.tabs == sim::Window::RecipeTabs) g.main_window() = &open(sim::Window::PizzaEditor);
            g.tabs() = &open(row.tabs);
            method(0x482f40, 1);
            for (uint32_t note = 0; note < 36; ++note) for (int32_t id = 998; id < 1032; ++id) {
                if (note != uint32_t(gui::Note::Button) && id > 1000) break;
                g.page_number(row.view) = 1;
                guest::call(row.handler, {guest::to_guest(g.tabs().get()), uint32_t(id), note, 0});
                record_state(g.page().get());
                record_state(g.tabs().get());
                record_state(g.main_window().get());
                for (int32_t v = 0; v < 8; ++v) record(uint32_t(g.page_number(v))), record(uint32_t(g.last_page_number(v)));
                record(guest::ref<uint8_t>(0x57c5e5));  // the pointer is over the tabs
                record(uint32_t(goals.tutorial_step()));
            }
        });
    }
}
INSTANTIATE_TEST_SUITE_P(Rows, Tabs, testing::Values(Row{"Recipes", 0x4d14d0, sim::Window::RecipeTabs, 5}, Row{"Statistics", 0x4d1830, sim::Window::StatisticsTabs, 6}, Row{"Options", 0x4d19d0, sim::Window::OptionTabs, 7}),
                         [](const auto& p) { return std::string(p.param.name); });
} // namespace pc2::live
