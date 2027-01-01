// The windows of the town, the headquarters, the options, the statistics and the glossary.
#include "saved_files.h"
#include "views.h"
#include <algorithm>
#include <set>
#include <span>
#include <string_view>
#include "port/guest_io.h"
#include "sim/ad_campaign.h"
#include "sim/building.h"
#include "sim/city.h"
#include "sim/clock.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/game.h"
#include "sim/game_windows.h"
#include "sim/messages.h"
#include "sim/lock.h"
#include "sim/missions.h"
#include "sim/new_list.h"
#include "sim/person.h"
#include "sim/player.h"
#include "sim/restaurant.h"
#include "sim/rivals.h"
#include "sim/texts.h"
#include "sim/view_town_ports.h"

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
// By the ratings, by the search for people in a house, and between the fields of what was found on the map.
const CompareOptions kLeftBehind{.ignore = {{0x579b04, 8}, {0x585798, 8}, {0x57df98, 20}, {0x57dfb1, 3}, {0x57dfb8, 4}}, .timeout_ms = 40'000};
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
        // The other threads of the game are not in the copies. What they were doing would never end.
        sim::Game& g = sim::game();
        g.windows_act() = g.rivals_act() = g.figures_act() = g.rivals_wait() = g.windows_wait() = g.figures_wait() = 0;
        g.rivals()->is_thinking() = 0;
        guest::call(guest::ref<guest::addr>(0x55c174), {to_guest(g.rivals_lock().section)});
        // The names of pictures have room for 64 characters. The original copies all of them from its stack, with whatever is there behind the
        // name.
        static guest::addr add_picture, set_picture;
        static const auto clear_behind_name = [](guest::addr w, uint32_t id) {
            if (auto* const p = guest::ptr<gui::PictureRef>(guest::ref<gui::Window>(w).tell(int32_t(id), gui::Kind::Picture, gui::Message::GetPicture)))
                std::fill(p->name + std::strlen(p->name), std::end(p->name), '\0');
        };
        add_picture = guest::hook(0x531850, "add picture", [](guest::Call& c) {
            const guest::addr w = c.r.ecx;
            const uint32_t id = c.args[0];
            c.r.eax = guest::thiscall(add_picture, w, {id, c.args[1], c.args[2], c.args[3]});
            clear_behind_name(w, id);
        }, 0x10, 6);
        set_picture = guest::hook(0x531910, "set picture", [](guest::Call& c) {
            const guest::addr w = c.r.ecx;
            const uint32_t id = c.args[0];
            c.r.eax = guest::thiscall(set_picture, w, {id, c.args[1]});
            clear_behind_name(w, id);
        }, 8, 7);
        gui::Window& w = build(Window::Message);
        w.handler = recorder;
        sim::game().main_window() = &w;
    }
    // A screen as the original makes it. The native one is the same, but takes its memory in another order, so it is made before the copies.
    static gui::Window& screen_for_both(Window kind) {
        static gui::Window* w;
        on_guest([kind] { w = &build(kind); });
        return *w;
    }
    // The original never sets the tag of a new message: it is what the memory held before. The native one begins with 0.
    static void forget_tags() {
        sim::List& all = sim::game().messages().all();
        for (int32_t i = 0; i < all.live; ++i) if (auto* const m = all.at<sim::Message>(i)) m->tag = 0;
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
            const bool one_by_one = mine().count < 3000;    // the first time, so that a failure names the element
            if (one_by_one) record(uint32_t(id));
            h.add(uint32_t(id));
            for (const int32_t v : {e.area.left, e.area.top, e.area.right, e.area.bottom}) h.add(uint32_t(v));
            if (e.kind == gui::Kind::Text || e.kind == gui::Kind::TextButton) {
                const char* const t = guest::ptr<char>(w->tell(id, e.kind, gui::Message::GetText));
                if (t) h.add_bytes(t, std::strlen(t));
                h.add(w->tell(id, e.kind, gui::Message::GetColour));
            } else if (e.kind == gui::Kind::Slider) h.add(w->tell(id, e.kind, gui::Message::GetValue));
            if (one_by_one) record(h.value());
        }
        record(h.value());
    }
    // The last step before the two copies began to differ.
    static void tell_where() {
        const Records &a = *records[0], &b = *records[1];
        uint32_t i = 0;
        while (i < std::min(a.count, b.count) && a.entries[i].value == b.entries[i].value) ++i;
        if (!b.count) i = a.count;                          // the original itself did not come to the end
        std::cout << "WHERE " << i << ":";
        for (uint32_t k = i - std::min(i, 24u); k < i; ++k) std::cout << std::format(" {}={}", a.entries[k].line, int32_t(a.entries[k].value));
        for (const auto* const r : {&a, &b}) {
            std::cout << " |";
            for (uint32_t k = i; k < std::min(i + 10, r->count); ++k) std::cout << std::format(" {}:{}", r->entries[k].line, int32_t(r->entries[k].value));
        }
        std::cout << "\n";
    }
    // Opens the window, sends everything that its elements can send, then the steps.
    static void all_events(const std::string& what, Window kind, const std::function<void()>& open, const Steps& more = {}, const std::set<int32_t>& leave_out = {}, bool with_mouse = true) {
        all_events(what, port::window_functions()[size_t(kind)].handler, open, more, leave_out, with_mouse);
    }
    static gui::Window* find(guest::addr handler) {
        auto& m = guest::ref<gui::MenuSystem>(menu);
        for (int32_t i = m.count - 1; i >= 0; --i) if (m.windows[i] && m.windows[i]->handler == handler) return m.windows[i].get();
        return nullptr;
    }
    // with_mouse: also the notes of canvases that come with a place on them; here it is missing.
    static void all_events(const std::string& what, guest::addr kind, const std::function<void()>& open, const Steps& more, const std::set<int32_t>& leave_out, bool with_mouse) {
        same(std::format("{} in {}", what, GetParam()), [&] {
            // The film library measures real time, and keeps an address of its own in what it gives back.
            guest::ref<guest::addr>(0x55c2ac) = guest::stdcall_thunk<+[](uint32_t) { return 1u; }>("BinkWait");
            guest::ref<guest::addr>(0x55c2b8) = guest::stdcall_thunk<+[](uint32_t film) { guest::ref<uint64_t>(film + 24) = 0; }>("BinkClose");
            use_main_window();
            open();
            gui::Window* w = find(kind);
            if (w) send(*w, {gui::Window::kNoElement, gui::Note::WindowShow});
            record_content(w = find(kind));
            if (!w) return;
            Steps steps, of_window;
            for (const Event& e : every_event(*w)) {        // the window itself is shown, hidden and closed only at the end
                if (e.value && e.note != gui::Note::Button && (e.note < gui::Note::Slider || e.note > gui::Note::SliderStart)) continue;
                if (e.id != gui::Window::kNoElement && !kNotes.contains(e.note)) continue;
                const bool is_of_window = e.note >= gui::Note::WindowHide || e.note == gui::Note::Shutdown;
                if (!with_mouse && e.note >= gui::Note::GraphicLeftPress && e.note <= gui::Note::GraphicRightRelease) continue;
                if (!leave_out.contains(e.id) && is_of_window == (e.id == gui::Window::kNoElement)) (is_of_window ? of_window : steps).push_back({e.id, e.note, e.value});
            }
            for (const Steps& s : {more, of_window}) steps.insert(steps.end(), s.begin(), s.end());
            for (const Step& s : steps) {
                if (!(w = find(kind))) {
                    open();
                    w = find(kind);
                }
                if (const gui::Element* const e = w->find(s.id); e && !e->visible) continue; // nobody can press it
                send(*w, s);
                record_content(find(kind));
            }
            method(0x482880);
            forget_tags();
        }, kLeftBehind);
        if (HasFailure()) tell_where();
    }
    // What elements send that some page listens to.
    static inline const std::set<gui::Note> kNotes{gui::Note::Button, gui::Note::GraphicLeftPress, gui::Note::GraphicLeftRelease, gui::Note::GraphicMove, gui::Note::GraphicRightPress, gui::Note::GraphicRightRelease,
                                                   gui::Note::Hover, gui::Note::HoverLeave, gui::Note::RightButtonDown, gui::Note::Slider, gui::Note::SliderChanged, gui::Note::SliderStart, gui::Note::Static, gui::Note::Edit};
    static inline const Steps kUsual{{sim::kHourHasPassed}, {sim::kDayHasPassed}, {sim::kPeopleMoved}, {sim::kRestaurantsHaveChanged}, {sim::kRewarded}, {sim::kPunished}, {sim::kMoneyHasChanged}, {sim::kHelpWasRead}};
    static Steps with_usual(Steps more) {
        more.insert(more.end(), kUsual.begin(), kUsual.end());
        return more;
    }
};
std::string name_of_save(const testing::TestParamInfo<const char*>& i) {
    std::string s = i.param;
    s.resize(s.size() - 4);
    std::ranges::replace(s, '-', '_');
    return s;
}
INSTANTIATE_TEST_SUITE_P(Saves, TownViews, testing::Values("autosave-0.piz", "campaign-london.piz", "day-one-noon.piz", "fresh-berlin.piz", "one-restaurant.piz", "own-recipe.piz", "staff-and-chair.piz", "third-quarter.piz"), name_of_save);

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
    for (const int32_t p : {0, 1, 40, 86}) more.push_back({sim::kAdvertisedIngredientChosen, gui::Note::Answer, 0, 0, p});
    for (const int32_t p : {0, 1, 2}) more.push_back({sim::kComparedRivalChosen, gui::Note::Answer, 0, 0, p, [p] { if (!sim::game().company_or_none(p)) sim::game().dialog_position() = 0; }});
    all_events("advertising", Window::TownAdvertising, [] { open_page(kTownPage, kTown, 6); }, with_usual(more));
}
TEST_P(TownViews, Administration) {
    begin();
    all_events("administration", Window::TownAdministration, [] { open_page(kAdministrationPage, kAdministration, 12); }, with_usual({{sim::kMayorPaid}}));
}

// ---- the statistics ----------------------------------------------------------------------------------------------------
TEST_P(TownViews, BalanceStatistics) {
    begin();
    Steps more{{sim::kRestaurantIsGone}, {sim::kOtherRestaurant, gui::Note::Answer, uint32_t(-1)}, {sim::kOtherRestaurant, gui::Note::Answer, 0}, {sim::kOtherRestaurant, gui::Note::Answer, 99}};
    for (int32_t p = 0; p < 6; ++p) more.push_back({sim::kPeriodChosen, gui::Note::Answer, 0, p, p});
    for (int32_t back = 0; back < 9; ++back) more.push_back({sim::kQuarterChosen, gui::Note::Answer, 0, 0, 0, [back] { sim::game().dialog_value() = std::max(sim::game().clock().year - back / 5, guest::ref<int32_t>(0x57dfbc)) * 8 + back % 5; }});
    all_events("balance", Window::StatisticsBalance, [] { open_page(kStatisticsPage, kStatistics, 4); }, with_usual(more));
}
TEST_P(TownViews, BranchStatistics) {
    begin();
    all_events("branches", Window::StatisticsBranches, [] { open_page(kStatisticsPage, kStatistics, 1); },
               with_usual({{sim::kOtherRestaurant, gui::Note::Answer, uint32_t(-1)}, {sim::kOtherRestaurant, gui::Note::Answer, 0}, {sim::kOtherRestaurant, gui::Note::Answer, 99}}));
}
TEST_P(TownViews, StaffStatistics) {
    begin();
    Steps more{{sim::kRestaurantWasChosen, gui::Note::Answer, 0, -1}, {sim::kRestaurantWasChosen, gui::Note::Answer, 0, 99}, {sim::kOtherRestaurant, gui::Note::Answer, uint32_t(-1)}, {sim::kOtherRestaurant, gui::Note::Answer, 99}};
    const sim::List& branches = own().restaurants();
    if (branches.count && branches.at<sim::Restaurant>(0)->staff().count > 2)   // without people no page asks this
        for (const Step& s : Steps{{sim::kRestaurantWasChosen, gui::Note::Answer, 0, 0}, {sim::kSkillCourse}, {sim::kSpeedCourse}, {sim::kTreatment}, {sim::kSkillCourse, gui::Note::Answer, 0, 0, 0, [] { own().money() = 0; }},
                                   {sim::kOtherRestaurant, gui::Note::Answer, 0}, {sim::kDismissEmployee}, {sim::kDismissEmployee}}) more.push_back(s);
    all_events("staff", Window::StatisticsStaff, [] { open_page(kStatisticsPage, kStatistics, 2); }, with_usual(more));
}
TEST_P(TownViews, RecipeStatistics) {
    begin();
    all_events("recipes", Window::StatisticsRecipes, [] { open_page(kStatisticsPage, kStatistics, 3); },
               with_usual({{sim::kOtherRestaurant, gui::Note::Answer, 0}, {sim::kOtherRestaurant, gui::Note::Answer, uint32_t(-1)}, {sim::kRecipesOfChosen, gui::Note::Answer, 0, 0}, {sim::kRecipesOfChosen, gui::Note::Answer, 0, -1}}));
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
        sim::game().glossary_topic() = page;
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
namespace {
sim::City& town() { return sim::game().played_city(); }
sim::Building* building(sim::BuildingType type, int32_t company = sim::City::kNobody) {
    const sim::List& all = town().buildings();
    for (int32_t i = 0; i < all.count; ++i) if (auto* const b = all.at<sim::Building>(i); b->type() == type && b->company() == company) return b;
    return nullptr;
}
// A house of the user for his people, of a level from 0 on.
void found_headquarters(int32_t level) {
    const int32_t number = own().number();
    if (!own().headquarters()) {
        sim::Building& b = *building(sim::BuildingType::Residence);
        b.type() = sim::BuildingType::Headquarters;
        b.company() = number;
        own().headquarters() = &b;
    }
    town().headquarters_level()[number] = level + 1;
}
} // namespace
class HeadquartersViews : public TownViews {
protected:
    // For houses of different size, for people in different training, and with and without money.
    void page(const char* name, Window kind, int32_t number, const Steps& more) {
        begin();
        for (const auto& [level, money] : {std::pair{0, 5'000'000.0}, {2, 5'000'000.0}, {5, 0.0}})
            all_events(std::format("{} of level {} with {}", name, level, money), kind, [=] {
                found_headquarters(level);
                own().money() = money;
                sim::game().shown_building() = own().headquarters();
                open_page(kHeadquartersPage, kHeadquarters, number);
            }, more);
    }
};
INSTANTIATE_TEST_SUITE_P(Saves, HeadquartersViews, testing::Values("autosave-0.piz", "campaign-london.piz", "fresh-berlin.piz", "third-quarter.piz"), name_of_save);
TEST_P(HeadquartersViews, Syndicate) { page("syndicate", Window::Syndicate, 7, with_usual({})); }
TEST_P(HeadquartersViews, Guards) { page("guards", Window::HeadquartersGuards, 8, with_usual({})); }
TEST_P(HeadquartersViews, Extension) { page("extension", Window::HeadquartersExpansion, 9, with_usual({{sim::kBuild}})); }
TEST_P(HeadquartersViews, Information) { page("information", Window::HeadquartersInformation, 10, with_usual({})); }

// ---- houses -------------------------------------------------------------------------------------------------------------------
TEST_P(TownViews, ConstructBuilding) {
    begin();
    for (const double money : {5'000'000.0, 0.0}) {
        Steps more;
        for (int32_t kind = 0; kind < 4; ++kind) {
            more.push_back({8040 + kind, gui::Note::Hover});
            more.push_back({sim::kRewarded});
            more.push_back({8040 + kind, gui::Note::HoverLeave});
            more.push_back({8040 + kind, gui::Note::Button});
            more.push_back({sim::kPunished});
            more.push_back({sim::kBuild, gui::Note::Answer, 0, 0, 0, [] {   // each on a house of its own
                const sim::List& all = town().buildings();
                for (int32_t i = 0; i < all.count; ++i) if (auto* const b = all.at<sim::Building>(i); b->type() == sim::BuildingType::Residence && b->company() == sim::City::kNobody && !b->hours_of_work()) {
                    sim::game().shown_building() = b;
                    break;
                }
            }});
        }
        all_events(std::format("building with {}", money), Window::ConstructBuilding, [money] {
            own().money() = money;
            sim::game().shown_building() = building(sim::BuildingType::Residence);
            open_page(kTownPage, kTown, 3);
        }, with_usual(more));
    }
}
TEST_P(TownViews, RentBuilding) {
    begin();
    for (const bool from_map : {false, true}) for (const double money : {5'000'000.0, 0.0})
        all_events(std::format("renting with {}, {}", money, from_map), Window::RentBuilding, [=] {
            own().money() = money;
            sim::Building* const b = building(sim::BuildingType::EmptyRestaurant);
            sim::game().shown_building() = from_map ? b ? b : building(sim::BuildingType::EmptyWarehouse) : nullptr;
            open_page(kTownPage, kTown, 11);
        }, with_usual({{1263, gui::Note::Button}, {1103, gui::Note::Button}, {sim::kRentBuilding}, {sim::kRentBuilding}, {1264, gui::Note::Button}, {1276, gui::Note::Button}, {1103, gui::Note::Button}, {sim::kRentBuilding}, {sim::kPageLeft}}));
}
TEST_P(TownViews, Police) {
    begin();
    all_events("police", Window::TownPolice, [] {
        sim::game().shown_building() = building(sim::BuildingType::Police);
        open_page(kAdministrationPage, kAdministration, 8);
    }, kUsual);
}
TEST_P(TownViews, PagesOfBuildings) {
    begin();
    same("houses", [] {
        sim::Game& g = sim::game();
        use_main_window();
        const int32_t view = g.view();
        for (const int32_t level : {0, 3}) for (const uint32_t orders : {0u, 1u}) {
            found_headquarters(0);
            std::set<std::pair<int32_t, int32_t>> seen;
            for (int32_t i = 0; i < town().buildings().count; ++i) {
                auto& b = *town().buildings().at<sim::Building>(i);
                if (!seen.insert({int32_t(b.type()), b.company()}).second) continue;
                town().headquarters_level()[own().number()] = level;
                g.view() = view;
                g.subject() = 0;
                record(uint32_t(b.type()));
                guest::call(0x4a9320, {to_guest(&b), orders});
                record_content(g.page().get());
                for (const int32_t v : {g.view(), g.page_number(1), g.page_number(2), g.page_number(3), g.subject(), g.next_view(), int32_t(to_guest(g.shown_building().get())), int32_t(to_guest(g.shown_restaurant().get()))}) record(uint32_t(v));
                if (g.dialog()) method(0x482890);
                g.next_view() = 0;
            }
        }
    }, kLeftBehind);
    if (HasFailure()) tell_where();
}
TEST_P(TownViews, Annoyances) {
    begin();
    same("annoyances", [] {
        sim::Game& g = sim::game();
        sim::Missions& m = g.missions();
        for (int32_t c = 0; c < sim::kCompanies; ++c) if (sim::Company* const company = g.company_or_none(c); company && company->restaurants().count) {
            g.shown_restaurant() = company->restaurants().at<sim::Restaurant>(0);
            for (int32_t level = 0; level < 6; ++level) {
                found_headquarters(level);
                int32_t* const counters[] = {&m.free_attacks(), &m.half_price_annoyances(), &m.dear_everything(), &m.free_rats(), &m.dear_rats()};
                if (level) *counters[level - 1] = 1;
                gui::Window& w = build(Window::RivalAnnoyances);
                guest::call(0x4b63f0, {to_guest(&w)});
                record_content(&w);
                if (level) *counters[level - 1] = 0;
            }
        }
    });
    if (HasFailure()) tell_where();
}

// ---- the screens -----------------------------------------------------------------------------------------------------------------
namespace {
guest::addr mouse_at(int32_t x, int32_t y) {
    static guest::addr place;
    if (!place) place = guest::alloc(sizeof(gui::Mouse));
    guest::ref<gui::Mouse>(place) = {{x, y}, {0, 0}, 0, 0};
    return place;
}
} // namespace
TEST_P(TownViews, TownScreen) {
    begin();
    const auto show = [](sim::BuildingType t) { return [t] { sim::game().shown_building() = building(t); }; };
    const auto work = [] {
        sim::Building& b = *building(sim::BuildingType::Residence);
        town().start_work(b, sim::Work::Restaurant, own().number(), sim::BuildingType::Any, -1);
        sim::game().shown_building() = &b;
    };
    const auto extend = [work] {                              // from the screen of the headquarters, with its tabs
        work();
        const guest::addr room = words("");
        sim::game().view() = 2;
        sim::game().tabs() = guest::ptr<gui::Window>(guest::call(0x427930, {room}));
    };
    Steps more{{sim::kPosterPutUp, gui::Note::Answer, 0, 0, 0, show(sim::BuildingType::Poster)}, {sim::kPosterChosen, gui::Note::Answer, 0, 0, 0, show(sim::BuildingType::Poster)},
               {sim::kPublicBuildingShown, gui::Note::Answer, 0, 0, 0, show(sim::BuildingType::School)}, {sim::kBuildHere, gui::Note::Answer, 0, 0, 0, show(sim::BuildingType::Residence)},
               {sim::kPageLeft}, {sim::kPageClosed}, {sim::kWorkBegan, gui::Note::Answer, 0, 0, 0, work},
               {sim::kTownChosen}, {sim::kDayHasPassed}, {sim::kBuildingChosen}, {sim::kBuildingCancelled, gui::Note::Answer, 0, 0, 0, show(sim::BuildingType::Residence)}, {sim::kTabsChanged}, {sim::kLeaveProgram}, {sim::kRestaurantsHaveChanged}, {sim::kRecruitCriminals}, {sim::kExtensionBegan, gui::Note::Answer, 0, 0, 0, extend}};
    all_events("town screen", Window::TownScreen, [] {
        sim::game().view() = 1;
        gui::Window& w = build(Window::TownScreen);
        guest::call(0x4a90a0, {to_guest(&w)});
    }, more, {}, false);
    same("town screen, with places", [] {
        sim::Game& g = sim::game();
        g.view() = 1;
        use_main_window();
        gui::Window& w = build(Window::TownScreen);
        guest::call(0x4a90a0, {to_guest(&w)});
        const auto at = [&](const Step& s) {
            send(w, s);
            record_content(&w);
            for (const int32_t v : {g.view(), g.page_number(1), g.page_number(2), g.page_number(3), g.subject(), int32_t(to_guest(g.shown_building().get())), int32_t(to_guest(g.shown_person().get()))}) record(uint32_t(v));
            if (g.dialog()) method(0x482890);
            g.view() = 1;
        };
        for (int32_t y = 40; y < 520; y += 60) for (int32_t x = 20; x < 560; x += 60)
            for (const gui::Note n : {gui::Note::GraphicLeftPress, gui::Note::GraphicMove}) at({1040, n, mouse_at(x, y)});
        std::set<sim::BuildingType> seen;
        for (int32_t i = 0; i < town().buildings().count; ++i) {
            auto& b = *town().buildings().at<sim::Building>(i);
            if (!seen.insert(b.type()).second) continue;
            at({sim::kBuildingRented, gui::Note::Answer, to_guest(&b)});
            at({sim::kBuildingChosen, gui::Note::Answer, 0, int32_t(to_guest(&b))});
            at({sim::kGuardPlace, gui::Note::Answer, to_guest(&b)});
        }
        if (own().restaurants().count) at({sim::kEnterRestaurant, gui::Note::Answer, to_guest(own().restaurants().at<sim::Restaurant>(0))});
        for (const uint8_t free_game : {1, 0}) {            // the way to the next town is only there in a campaign
            const uint8_t before = guest::ref<uint8_t>(0x57bb20);
            if (!free_game && before) continue;
            guest::ref<uint8_t>(0x57bb20) = free_game;
            at({sim::kCityLeft});
            for (const guest::addr a : {0x57bb40u, 0x57bb44u, 0x57bb54u, 0x57c5c0u, 0x57c254u}) record(guest::ref<uint32_t>(a));
            guest::ref<uint8_t>(0x57bb20) = before;
        }
        guest::call(0x4a9080, {0});
    }, kLeftBehind);
    if (HasFailure()) tell_where();
}
// The rental and statistics pages register their cleanup callbacks by address. Compare the
// state they leave behind even if no simulated button press happens to close the window.
TEST_P(TownViews, CloseRentAndStatisticsPages) {
    begin();
    same("release the list of buildings and its price order", [] {
        use_main_window();
        sim::game().shown_building() = nullptr;
        open_page(kTownPage, kTown, 11);
        guest::call(0x4a6f80);
        record(guest::ref<guest::addr>(0x57d288));
        record(guest::ref<guest::addr>(0x57d28c));
    }, kLeftBehind);
    gui::Window& screen = screen_for_both(Window::StatisticsScreen);
    same("close the money display and reset statistics", [&screen] {
        use_main_window();
        open_page(kStatisticsPage, kStatistics, 4);
        guest::call(0x4b5110, {to_guest(&screen)});
        guest::call(0x4b50f0);
        record(guest::ref<uint32_t>(0x56a800));
    }, kLeftBehind);
}
TEST_P(TownViews, StatisticsScreen) {
    begin();
    Steps more{{sim::kOtherStatistics}, {sim::kRestaurantWasChosen, gui::Note::Answer, 0, 0}, {sim::kRestaurantWasChosen, gui::Note::Answer, 0, 99}, {sim::kOtherRestaurant, gui::Note::Answer, 0}, {sim::kOtherRestaurant, gui::Note::Answer, 99},
               {sim::kStatisticsPageChanges}, {sim::kTabsChanged}, {sim::kLeaveProgram}, {sim::kRestaurantsHaveChanged}};
    gui::Window& w = screen_for_both(Window::StatisticsScreen);
    for (const int32_t page : {4, 5}) all_events(std::format("statistics screen {}", page), Window::StatisticsScreen, [page, &w] {
        open_page(kStatisticsPage, kStatistics, page);
        guest::call(0x4b5110, {to_guest(&w)});
        const guest::addr room = words("");
        sim::game().tabs() = guest::ptr<gui::Window>(guest::call(0x430ed0, {room})); // the ones of this view
    }, more, {}, false);
}
TEST_P(TownViews, OptionsScreen) {
    begin();
    constexpr guest::addr kHandler = 0x4a2670;
    all_events("options screen", kHandler, [] {
        const guest::addr room = words("");
        const guest::addr w = guest::call(0x4275a0, {room});
        call(0x523d60, {guest::ref<uint32_t>(room)});
        sim::game().view() = kOptions;
        guest::call(0x4a24a0, {w});
    }, {{sim::kLeaveProgram}, {sim::kRestaurantsHaveChanged}, {sim::kTabsChanged}, {sim::kOtherStatistics}, {sim::kHourHasPassed}}, {}, false);
}

// ---- saved games -----------------------------------------------------------------------------------------------------------------
namespace {
bool g_can_save;
// A stream with nothing but its state: this points to the distance of the state, where the destructor is found as well.
guest::addr g_stream_table, g_stream_destructors;           // made once for all: native code takes memory from the same place
uint32_t make_stream(guest::addr at, bool good) {
    guest::ref<uint32_t>(at) = g_stream_table;
    guest::ref<uint32_t>(at + 0x20) = g_stream_destructors;
    guest::ref<uint32_t>(at + 0x28) = good ? 0 : 4;
    return at;
}
// The files have no games in them: nothing is loaded, and the page hears that a part was missing.
struct FilesWithoutGames final : sim::TownViewPorts {
    struct Loaded final : Loading {
        Loading* file;
        bool good() override { return file->good(); }
        void skip(uint32_t bytes) override { file->skip(bytes); }
        bool load(sim::Game&, sim::Ptr<const char>& error) override { return error = sim::texts()[22], true; }
    } loaded;
    sim::TownViewPorts& real = sim::town_view_ports();
    bool position(gui::Window& w, int32_t id, int32_t& x, int32_t& y) override { return real.position(w, id, x, y); }
    void at_end(gui::Window& w, Page p) override { real.at_end(w, p); }
    bool load_game(const char* path) override { return real.load_game(path); }
    sim::Ptr<const char>& load_error() override { return real.load_error(); }
    std::vector<std::string> saved_games(const char* pattern) override { return real.saved_games(pattern); }
    bool read_head(const char* path, sim::SaveHead& head) override { return real.read_head(path, head); }
    bool file_exists(const char* path) override { return real.file_exists(path); }
    bool remove_file(const char* path) override { return real.remove_file(path); }
    void format_date(const sim::SaveHead::Time& t, char (&date)[64], char (&time)[64]) override { real.format_date(t, date, time); }
    Loading& open_save(const char* path) override { return loaded.file = &real.open_save(path), loaded; }
    void close_save() override { real.close_save(); }
    void show_loading() override { real.show_loading(); }
    void show_hourglass(bool on) override { real.show_hourglass(on); }
    float darkness() override { return real.darkness(); }
    sim::SpriteLibrary& library() override { return real.library(); }
    sim::Surface& display() override { return real.display(); }
};
} // namespace
class SavedGames : public TownViews {
protected:
    static constexpr uint8_t kBeginOfLoad[] = {0x6a, 0xff, 0x68, 0x2e, 0x88, 0x55, 0x00};
    // In both copies, at the begin of a script.
    static void use_files(int32_t count) {
        serve_files(count);
        g_can_save = true;
        replace(0x54f613, [](guest::Call& c) {
            const SavedFile* const f = find_file(guest::ptr<char>(c.args[0]));
            record(f != nullptr);
            c.r.eax = f ? 0 : uint32_t(-1);
            if (f) g_files.erase(g_files.begin() + (f - g_files.data()));
        }, 0);
        guest::ref<guest::addr>(0x55c278) = guest::stdcall_thunk<+[](uint32_t, uint32_t which) { return which; }>("LoadCursorA");
        guest::ref<guest::addr>(0x55c254) = guest::stdcall_thunk<+[](uint32_t, uint32_t what, uint32_t cursor) { record(what); record(cursor); return 0u; }>("SetClassLongA");
        guest::ref<guest::addr>(0x55c264) = guest::stdcall_thunk<+[](uint32_t, uint32_t message, uint32_t, uint32_t cursor) { record(message); record(cursor); return 1u; }>("PostMessageA");
        replace(0x406910, [](guest::Call& c) {              // without the picture behind the window
            record(c.args[0]);
            guest::ref<guest::addr>(0x57c5f4) = guest::call(0x474b90, {words("")});
        }, 0);
        // Files that are written, and what is read of one that is loaded.
        g_stream_table = guest::alloc(8);
        g_stream_destructors = guest::alloc(4);
        guest::ref<uint32_t>(g_stream_table + 4) = 0x20;
        guest::ref<uint32_t>(g_stream_destructors) = guest::make_thunk("end of a stream", [](guest::Call& c) { guest::call(0x54dd78, {c.r.ecx - 0x20}); }, 4);
        replace(0x54d140, [](guest::Call& c) { record(c.args[1]); c.r.eax = make_stream(c.r.ecx, g_can_save); }, 0x10);
        static uint32_t position;
        position = 0;
        replace(0x54cc2b, [](guest::Call& c) { position += c.args[1]; c.r.eax = c.r.ecx; }, 8);
        replace(0x54d272, [](guest::Call& c) { c.r.eax = position; }, 0);
        replace(0x54d20a, [](guest::Call& c) { position = c.args[0]; c.r.eax = c.r.ecx; }, 4);
        replace(0x54cc99, [](guest::Call& c) { const SavedFile* const f = find_file(guest::ptr<char>(c.args[0])); record(f != nullptr); c.r.eax = make_stream(c.r.ecx, f != nullptr); }, 0x10);
        replace(0x54cbc1, [](guest::Call& c) { record(c.args[1]); c.r.eax = c.r.ecx; }, 8);
        replace(0x488110, [](guest::Call& c) { guest::ref<uint32_t>(c.args[1]) = to_guest(sim::texts()[22]); c.r.eax = 1; }, 8);
        if (&mine() == records[1]) {                        // native code loads directly
            static FilesWithoutGames ports;
            sim::set_town_view_ports(ports);
        }
    }
    // What native code gives to Windows while it writes a file comes from here, too.
    static CompareOptions saving() {
        CompareOptions o = kLeftBehind;
        on_guest([&] { o.ignore.emplace_back(guest::alloc(16), 0x10000); });
        return o;
    }
};
INSTANTIATE_TEST_SUITE_P(Saves, SavedGames, testing::Values("third-quarter.piz", "campaign-london.piz"), name_of_save);
TEST_P(SavedGames, Lists) {
    begin();
    same("lists", [] {
        for (const int32_t count : {0, 1, 4, 5, 20}) {
            use_files(count);
            record(guest::call(0x4a13e0));
            for (const uint32_t with_new : {0u, 1u}) {
                const guest::addr place = words("");
                sim::List* const list = sim::new_list();
                guest::ref<uint32_t>(place) = to_guest(list);
                guest::call(0x4a1940, {to_guest(list), with_new});
                record(uint32_t(list->count));
                for (int32_t i = 0; i < list->count; ++i) {
                    const auto& e = *list->at<sim::ListEntry>(i);
                    Hash h;
                    for (const char* const t : {static_cast<const char*>(e.text), static_cast<const char*>(e.second.get()), static_cast<const char*>(e.third.get())}) if (t) h.add_bytes(t, std::strlen(t));
                    record(h.value());
                    record(e.value);
                    record(uint32_t(e.extra));
                }
                guest::call(0x4a1aa0, {place});
                record(guest::ref<uint32_t>(place));
            }
        }
    });
    if (HasFailure()) tell_where();
}
TEST_P(SavedGames, AreThere) {
    begin();
    // The original asks the C library, which remembers the error in memory of its own, and gets that from its small heap: a table and the blocks.
    constexpr guest::addr kSmallHeap = 0x585bdc;
    same("saved games", [] { for (const int32_t count : {0, 1, 5}) use_files(count), record(guest::call(0x4a1450)); }, {.ignore = {{0x585798, 8}, {guest::ref<guest::addr>(kSmallHeap), 0x140}, {0x10020000, 0x4000000}}});
}
TEST_P(SavedGames, Load) {
    begin();
    same("loading", [] {                                    // a damaged file would delete the game, and wait for its threads
        use_files(20);
        // The game around has a hook on loading, so the native function has to be put there by hand.
        constexpr guest::addr kLoad = 0x4a0b80;
        std::memcpy(guest::ptr(kLoad), kBeginOfLoad, sizeof kBeginOfLoad);
        if (&mine() == records[1]) for (const port::Replacement& r : port::town_view_functions()) if (r.function == kLoad) guest::hook(r.function, r.name, r.handler, r.arg_bytes, 7);
        use_main_window();
        open_page(kOptionsPage, kOptions, 1);
        const auto at = [&](const Step& s) {
            gui::Window* const w = ViewCompare::find(Window::LoadGame);
            record(w != nullptr);
            if (!w) return;
            send(*w, s);
            record_content(ViewCompare::find(Window::LoadGame));
            if (s.note != gui::Note::Button && sim::game().dialog()) method(0x482890);
        };
        for (const int32_t id : {8000, 8002, 1092, 1094, 1104}) for (const gui::Note n : {gui::Note::Button, gui::Note::RightButtonDown}) at({id, n});
        at({sim::kDeleteGame});
        at({sim::kDeleteGame});                             // is gone already
        for (const uint32_t v : {0u, 300u, 600u}) for (const gui::Note n : {gui::Note::Slider, gui::Note::SliderChanged}) at({1122, n, v});
        at({1093, gui::Note::Button});
        at({sim::kLoadChosenGame});
        at({sim::kLeaveProgram});
        g_files.clear();
        at({sim::kLoadChosenGame});                    // the file is not there any more
        if (sim::game().page()) method(0x482880);
    }, saving());
    if (HasFailure()) tell_where();
}
TEST_P(SavedGames, Save) {
    begin();
    for (const int32_t count : {3, 20}) same(std::format("saving, {} files", count), [count] {
        use_files(count);
        use_main_window();
        const auto open = [] { open_page(kOptionsPage, kOptions, 2); };
        open();
        const auto at = [&](const Step& s) {
            gui::Window* const w = ViewCompare::find(Window::SaveGame);
            record(w != nullptr);
            if (!w) return;
            send(*w, s);
            record_content(ViewCompare::find(Window::SaveGame));
            if (s.note != gui::Note::Button && sim::game().dialog()) method(0x482890);
        };
        for (const int32_t id : {8000, 8002, 8029, 8030, 8031}) for (const gui::Note n : {gui::Note::Button, gui::Note::RightButtonDown}) at({id, n});
        at({sim::kDeleteGame});
        if (count > 13) for (const uint32_t v : {0u, 300u}) for (const gui::Note n : {gui::Note::Slider, gui::Note::SliderChanged}) at({1122, n, v});
        at({8030, gui::Note::Button});
        at({sim::kReplaceGame});
        at({sim::kSaveGame, gui::Note::Answer, words("A new name")});
        guest::call(0x4a21a0, {});
        at({8029, gui::Note::Button});
        g_can_save = false;
        at({sim::kSaveGame, gui::Note::Answer, words("Another name")});
        at({sim::kLeaveProgram});
        for (const guest::addr a : {0x568d00u, 0x57cfd0u}) record(guest::ref<uint32_t>(a));
        guest::ref<int32_t>(0x568d00) = -1;
        guest::call(0x4a21a0, {});
        record(uint32_t(sim::game().next_view()));
        method(0x482880);
    }, saving());
    if (HasFailure()) tell_where();
}
// What the pages of the statistics show is part of a saved game.
TEST_P(SavedGames, Statistics) {
    begin();
    same("statistics in saved games", [] {
        Stream::bytes.clear();
        Stream::read_at = 0;
        replace(Stream::kWrite, Stream::write, 8);
        replace(Stream::kRead, Stream::read, 8);
        for (const guest::addr f : {0x4aa700u, 0x4ac400u, 0x4b0d60u, 0x4b3ce0u}) guest::call(f, {1});
        for (const uint8_t b : Stream::bytes) record(b);
        for (uint8_t& b : Stream::bytes) b = uint8_t(b * 7 + 1);
        for (const guest::addr f : {0x4aa6c0u, 0x4ac3c0u, 0x4b0d40u, 0x4b3ca0u}) guest::call(f, {1});
        record(uint32_t(Stream::read_at));
    });
}
} // namespace pc2::live
