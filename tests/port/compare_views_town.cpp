// The windows of the town, the headquarters, the options, the statistics and the glossary.
#include "views.h"
#include <set>
#include "port/guest_io.h"
#include "sim/ad_campaign.h"
#include "sim/building.h"
#include "sim/city.h"
#include "sim/clock.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/game.h"
#include "sim/game_windows.h"
#include "sim/missions.h"
#include "sim/person.h"
#include "sim/player.h"
#include "sim/restaurant.h"

namespace pc2::live {
using sim::Window;
using guest::to_guest;

namespace {
constexpr guest::addr kTownPage = 0x484650, kHeadquartersPage = 0x4848b0, kAdministrationPage = 0x484a90, kStatisticsPage = 0x484de0, kOptionsPage = 0x484f60;
constexpr int32_t kTown = 1, kHeadquarters = 2, kAdministration = 3, kStatistics = 6, kOptions = 7;

[[maybe_unused]] sim::Company& own() { return *sim::game().company(sim::game().own_company()); }
struct Step {
    int32_t id;
    gui::Note note = gui::Note::Answer;
    uint32_t value = 0;
    int32_t dialog_value = 0, dialog_position = 0;
    std::function<void()> before = {};
};
using Steps = std::vector<Step>;
} // namespace

class TownViews : public ViewCompare, public testing::WithParamInterface<const char*> {
protected:
    void begin() { start(GetParam()); }
    static gui::Window& build(Window kind) {
        const guest::addr room = words("");
        auto& w = guest::ref<gui::Window>(guest::call(port::window_functions()[size_t(kind)].builder, {room}));
        call(0x523d60, {guest::ref<uint32_t>(room)});
        return w;
    }
    // The window of the game's view: here it only writes down what it is told.
    static void use_main_window() {
        gui::Window& w = build(Window::Message);
        w.handler = recorder;
        sim::game().main_window() = &w;
    }
    static void open_page(guest::addr opener, int32_t view, int32_t page) {
        sim::Game& g = sim::game();
        g.view() = view;
        g.page_number(view) = page;
        if (g.page()) method(0x482880);
        const uint32_t number = opener == kTownPage ? method(opener, 0) : method(opener);
        call(0x523d60, {number});
    }
    static void send(gui::Window& w, const Step& s) {
        next(s);
        guest::call(w.handler, {to_guest(&w), uint32_t(s.id), uint32_t(s.note), s.value});
    }
    static void next(const Step& s) {
        sim::Game& g = sim::game();
        g.dialog_value() = s.dialog_value;
        g.dialog_position() = s.dialog_position;
        if (s.before) s.before();
        record(uint32_t(s.id));
        record(uint32_t(s.note));
    }
    // What stands in a window: the texts, values and pictures of all elements.
    static void record_content(gui::Window* w) {
        record_state(w);
        if (!w) return;
        Hash h;
        for (int32_t i = 0; i < w->count; ++i) {
            const int32_t id = w->in_order[i].id;
            const gui::Element& e = *w->in_order[i].element;
            h.add(uint32_t(id));
            for (const int32_t v : {e.area.left, e.area.top, e.area.right, e.area.bottom}) h.add(uint32_t(v));
            if (e.kind == gui::Kind::Text || e.kind == gui::Kind::TextButton) {
                const char* const t = guest::ptr<char>(w->tell(id, e.kind, gui::Message::GetText));
                if (t) h.add_bytes(t, std::strlen(t));
                h.add(w->tell(id, e.kind, gui::Message::GetColour));
            } else if (e.kind == gui::Kind::Slider) h.add(w->tell(id, e.kind, gui::Message::GetValue));
        }
        record(h.value());
    }
    // Opens the window, sends everything that its elements can send, then the steps.
    static void all_events(const std::string& what, Window kind, const std::function<void()>& open, const Steps& more = {}, const std::set<int32_t>& leave_out = {}) {
        same(std::format("{} in {}", what, GetParam()), [&] {
            use_main_window();
            open();
            gui::Window* w = find(kind);
            record_content(w);
            if (!w) return;
            Steps steps;
            for (const Event& e : every_event(*w)) if (!leave_out.contains(e.id)) steps.push_back({e.id, e.note, e.value});
            steps.insert(steps.end(), more.begin(), more.end());
            for (const Step& s : steps) {
                if (!(w = find(kind))) {
                    open();
                    w = find(kind);
                }
                next_place();
                send(*w, s);
                record_content(find(kind));
            }
        });
    }
    static void next_place() {}
    static inline const Steps kUsual{{sim::kHourPassed}, {sim::kDayPassed}, {sim::kPeopleMoved}, {sim::kRestaurantsChanged}, {sim::kRewarded}, {sim::kPunished}, {sim::kMoneyMoved}, {sim::kHelpWasRead}};
    static Steps with_usual(Steps more) {
        more.insert(more.end(), kUsual.begin(), kUsual.end());
        return more;
    }
};
INSTANTIATE_TEST_SUITE_P(Saves, TownViews, testing::Values("autosave-0.piz", "campaign-london.piz", "day-one-noon.piz", "fresh-berlin.piz", "one-restaurant.piz", "own-recipe.piz", "staff-and-chair.piz", "third-quarter.piz"),
                         [](const auto& i) { std::string s = i.param; s.resize(s.size() - 4); std::ranges::replace(s, '-', '_'); return s; });

// ---- the town -----------------------------------------------------------------------------------------------------------
TEST_P(TownViews, Information) {
    begin();
    all_events("information", Window::TownInformation, [] { open_page(kTownPage, kTown, 1); }, kUsual);
}
TEST_P(TownViews, Character) {
    begin();
    all_events("character", Window::TownCharacters, [] { open_page(kTownPage, kTown, 2); }, kUsual);
}
TEST_P(TownViews, Aims) {
    begin();
    all_events("aims", Window::TownAims, [] { open_page(kTownPage, kTown, 4); }, with_usual({{sim::kLeaveCity}}));
}
TEST_P(TownViews, Balance) {
    begin();
    all_events("balance", Window::TownBalance, [] { open_page(kTownPage, kTown, 5); }, kUsual);
}
TEST_P(TownViews, Advertising) {
    begin();
    Steps more;
    for (const int32_t p : {0, 5, 12}) more.push_back({sim::kSloganChosen, gui::Note::Answer, 0, 0, p});
    for (const int32_t p : {0, 1, 40, 86}) more.push_back({sim::kIngredientChosen, gui::Note::Answer, 0, 0, p});
    for (const int32_t p : {0, 1, 2}) more.push_back({sim::kRivalChosen, gui::Note::Answer, 0, 0, p, [p] { if (!sim::game().company_or_none(p)) sim::game().dialog_position() = 0; }});
    all_events("advertising", Window::TownAdvertising, [] { open_page(kTownPage, kTown, 6); }, with_usual(more));
}
TEST_P(TownViews, Administration) {
    begin();
    all_events("administration", Window::TownAdministration, [] { open_page(kAdministrationPage, kAdministration, 12); }, with_usual({{sim::kMayorPaid}}));
}

// ---- the statistics ----------------------------------------------------------------------------------------------------
TEST_P(TownViews, BalanceStatistics) {
    begin();
    Steps more{{sim::kRestaurantGone}, {sim::kRestaurantShown, gui::Note::Answer, uint32_t(-1)}, {sim::kRestaurantShown, gui::Note::Answer, 0}, {sim::kRestaurantShown, gui::Note::Answer, 99}};
    for (int32_t p = 0; p < 6; ++p) more.push_back({sim::kPeriodChosen, gui::Note::Answer, 0, p, p});
    for (int32_t back = 0; back < 9; ++back) more.push_back({sim::kQuarterChosen, gui::Note::Answer, 0, 0, 0, [back] { sim::game().dialog_value() = (sim::game().clock().year - back / 5) * 8 + back % 5; }});
    all_events("balance", Window::StatisticsBalance, [] { open_page(kStatisticsPage, kStatistics, 4); }, with_usual(more));
}
TEST_P(TownViews, BranchStatistics) {
    begin();
    all_events("branches", Window::StatisticsBranches, [] { open_page(kStatisticsPage, kStatistics, 1); },
               with_usual({{sim::kRestaurantShown, gui::Note::Answer, uint32_t(-1)}, {sim::kRestaurantShown, gui::Note::Answer, 0}, {sim::kRestaurantShown, gui::Note::Answer, 99}}));
}
TEST_P(TownViews, StaffStatistics) {
    begin();
    all_events("staff", Window::StatisticsStaff, [] { open_page(kStatisticsPage, kStatistics, 2); },
               with_usual({{sim::kTrainSkill}, {sim::kTrainSpeed}, {sim::kCure}, {sim::kRestaurantChosen, gui::Note::Answer, 0, -1}, {sim::kRestaurantChosen, gui::Note::Answer, 0, 0}, {sim::kRestaurantChosen, gui::Note::Answer, 0, 99},
                           {sim::kRestaurantShown, gui::Note::Answer, uint32_t(-1)}, {sim::kRestaurantShown, gui::Note::Answer, 0}, {sim::kRestaurantShown, gui::Note::Answer, 99}, {sim::kDismiss}, {sim::kDismiss}}));
}
TEST_P(TownViews, RecipeStatistics) {
    begin();
    all_events("recipes", Window::StatisticsRecipes, [] { open_page(kStatisticsPage, kStatistics, 3); },
               with_usual({{sim::kRestaurantShown, gui::Note::Answer, 0}, {sim::kRestaurantShown, gui::Note::Answer, uint32_t(-1)}, {sim::kRecipesOfChosen, gui::Note::Answer, 0, 0}, {sim::kRecipesOfChosen, gui::Note::Answer, 0, -1}}));
}
TEST_P(TownViews, CompanyStatistics) {
    begin();
    all_events("companies", Window::StatisticsCompanies, [] { open_page(kStatisticsPage, kStatistics, 5); }, kUsual);
}

// ---- the glossary ------------------------------------------------------------------------------------------------------
TEST_P(TownViews, Glossary) {
    begin();
    constexpr Window kWindows[] = {Window::GlossaryPersons, Window::GlossaryHouses, Window::GlossaryBuildings, Window::GlossaryIcons};
    for (int32_t page = 0; page < 4; ++page) all_events(std::format("glossary {}", page), kWindows[page], [page] {
        sim::game().glossary_page() = page;
        open_page(kStatisticsPage, kStatistics, 6);
    });
}

// ---- the options --------------------------------------------------------------------------------------------------------
TEST_P(TownViews, Options) {
    begin();
    all_events("game", Window::GameOptions, [] { open_page(kOptionsPage, kOptions, 5); }, with_usual({{sim::kLeaveProgram}}));
    all_events("graphics", Window::GraphicOptions, [] { open_page(kOptionsPage, kOptions, 4); }, with_usual({{sim::kLeaveProgram}}));
}

// ---- the headquarters -------------------------------------------------------------------------------------------------------
TEST_P(TownViews, Headquarters) {
    begin();
    all_events("headquarters", Window::HeadquartersInformation, [] { open_page(kHeadquartersPage, kHeadquarters, 10); }, kUsual);
}
} // namespace pc2::live
