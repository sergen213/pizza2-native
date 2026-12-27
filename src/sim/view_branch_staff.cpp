// Pages of a restaurant of the user: its staff with the plan of their shifts, and the people who look for work.
#include <algorithm>
#include <array>
#include <cstdio>
#include "sim/branch_views.h"
#include "sim/building.h"
#include "sim/city.h"
#include "sim/game_queries.h"
#include "sim/gui_menu.h"
#include "sim/portraits.h"
#include "sim/program.h"
#include "sim/rivals.h"
#include "sim/sound.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"
#include "sim/view_pages_town.h"
#include "sim/view_tools.h"
#include "sim/visits.h"
#include "sim/window_events.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
constexpr int32_t kHelp = 8000;
constexpr int32_t kStaffPage = 2, kHiringPage = 11;
constexpr int kFirstTrade = 584, kFirstTradeWork = 588;     // phrases

int32_t course_price(Game& g, Employee& e, Employee::Measure m) {
    return ChangedPrice{g.missions().free_courses(), g.missions().dear_courses(), 0}.of(e.price_of(m));
}
ChangedPrice treatment_price(Game& g) { return {g.missions().free_treatments(), g.missions().dear_treatments(), 0}; }
void change_page(Game& g, int32_t page) {
    close_page(g);
    g.last_page_number(g.view()) = g.page_number(g.view());
    g.page_number(g.view()) = page;
    window_ports().menu().show(int32_t(open_restaurant_page(g)));
}
Role role_of(Profession p) { return Role(int32_t(Role::Cook) + int32_t(p)); }
// A shift is a slider between two ends that are pictures of their own. Slot 0 is drawn as one that comes from the day before.
constexpr int32_t kSlotWidth = 20, kDayWidth = 140;
int32_t left_end(int32_t slot) { return slot < 1 ? kDayWidth : -kSlotWidth; }           // from the place of the slot
int32_t right_end(int32_t slot) { return slot < kSlots - 1 ? kSlotWidth : -kDayWidth; }
} // namespace

// ---- staff ---------------------------------------------------------------------------------------------------------------
namespace {
namespace staff {
enum { kLast = 1103, kNext, kScrollBar, kTradeWork = 1138, kDismiss = 1151, kSkill, kSpeed = 1155, kBonus, kCure, kMood = 1304, kWage = 1321, kAbility, kName,
       kActive = 5000, kActiveName, kShifts = 6000, kEnds = 6028, kMarks = 6036, kRestaurantName = 8001, kValues = 9000, kFace = 9010, kHire = 9011 };
constexpr int32_t kLines = 7, kTrades = 4, kShiftSliders = kLines * kTrades, kNobody = -1;
constexpr int32_t kLeftEnds = 50'000, kRightEnds = 51'000;  // pictures that the plan adds
constexpr int32_t kPlanX = 49, kPlanY = 225, kLineHeight = 10;
constexpr int32_t kUsualTreatment = 500, kUsualBonus = 50;
constexpr int32_t kOfChosenPerson = 0x1d;                   // as Game::page_state(): the window about an employee, which has the same elements

auto& state() { return branch_views().staff; }
Restaurant& restaurant() { return *state().company->restaurants().at<Restaurant>(state().restaurant); }
Shift* marked_shift() { return restaurant().staff().at<Shift>(state().marked); }
void show_marked(gui::Window& w) { show_employee(w, *state().company, state().restaurant, false, state().marked); }
void show_plan(gui::Window& w, int32_t first) { show_shifts(w, first, *state().company, state().restaurant, state().marked); }
void show_treatment_price(gui::Window& w, Game& g) {
    char text[32];
    std::snprintf(text, sizeof text, texts()[text_id::kDollars], treatment_price(g).of(kUsualTreatment));
    w.set_button_text(kCure, text);
}
void fill_again(gui::Window& w, Game& g) { fill_branch_staff(w, g.page_state() == kOfChosenPerson, false); }
// To the one before or after the marked one.
void go_on(gui::Window& w, int32_t by) {
    auto& s = state();
    const int32_t count = restaurant().count_staff(kAll);
    s.marked += by;
    if (s.marked == -1) s.marked = count - 1;
    else if (s.marked == count) s.marked = 0;
    show_marked(w);
    if (count > kLines) s.first = std::min(s.marked, count - kLines);
    w.set_value(kScrollBar, s.first * kLine);
    show_plan(w, s.first);
}
void offer(Game& g, int32_t reply, int text, int32_t price) {
    char question[256];
    std::snprintf(question, sizeof question, texts()[text], price);
    ask(g, reply, texts()[text_id::kStaff], question, kNoAnswer, nullptr, -1, false);
}
void pay_bonus(gui::Window& w, Game& g) {
    constexpr Expense kWages[] = {Expense::Cooks, Expense::Managers, Expense::Waiters, Expense::Helpers};
    Employee& e = *marked_shift()->employee;
    if (e.motivation() >= 100) return;
    if (!state().company->pay(kWages[size_t(e.profession())], float(e.price_of(Employee::Measure::Bonus)), true, kAll)) {
        show_too_expensive(g);
        return;
    }
    e.apply(Employee::Measure::Bonus);
    print(w, kWage, "%d", e.wage());
    show_marked(w);
}
void pay_measure(gui::Window& w, Game& g, Employee::Measure m) {
    Employee& e = *marked_shift()->employee;
    Restaurant& r = restaurant();
    const bool is_treatment = m == Employee::Measure::Treatment;
    const int32_t price = is_treatment ? treatment_price(g).of(e.price_of(m)) : course_price(g, e, m);
    if (!r.spend(int(Expense::Training), float(price), true, kAll)) {
        show_too_expensive(g);
        return;
    }
    e.apply(m);
    if (is_treatment) treatment_price(g).use();
    show_marked(w);
    if (is_treatment) show_treatment_price(w, g);
    else ChangedPrice{g.missions().free_courses(), g.missions().dear_courses(), 0}.use();
}
void show_empty_plan(gui::Window& w) {
    for (int32_t line = 0; line < kLines; ++line) for (const int32_t end : {kLeftEnds, kRightEnds}) if (w.find(end + line)) w.remove(end + line);
    hide_all(w, kShifts, kShiftSliders);
    hide_all(w, kMarks, kLines);
    for (const int32_t value : {1, 3, 5, 7, 0, 2, 4, 6}) w.set_value(kValues + value, 0);
    state().marked = kNobody;
    w.set_text(kName, texts()[text_id::kNoStaff]);
    w.set_text(kTradeWork, texts()[text_id::kQualifications]);
    show_no_moods(w, kMood);
}
} // namespace staff
} // namespace
void fill_branch_staff(gui::Window& w, bool of_chosen_person, bool speaks) {
    using namespace staff;
    Game& g = game();
    auto& s = staff::state();
    if (Person* const p = g.shown_person().get(); p && speaks) window_ports().sound().say(int32_t(p->role()), int32_t(staff_problem(*p)), p->is_man());
    s.company = &own_company(g);
    w.set_text(kActiveName, texts()[text_id::kActive]);
    for (int32_t i = 0; i < kShiftSliders; ++i) w.follow_slider(kShifts + i, true);
    Restaurant* r = g.shown_restaurant().get();
    // Somebody who was just dismissed works nowhere. The original then looks for his plan in the restaurant that was seen last, even in one of a rival, and crashes.
    if (!r || r->company() != g.own_company()) r = s.company->restaurants().at<Restaurant>(s.restaurant);
    // A click on the small map lets go of him while the page stays open. The original crashes when the page is filled again after that.
    Employee* const e = of_chosen_person && g.shown_person() ? g.staff().at<Employee>(g.shown_person()->employee()) : nullptr;
    if (e) {
        if (Restaurant* const works_in = s.company->restaurants().at<Restaurant>(e->restaurant())) r = works_in;
        for (int32_t i = 0; i < r->count_staff(kAll); ++i) if (r->staff().at<Shift>(i)->employee.get() == e) s.marked = i;
        w.set_text(kRestaurantName, r->name());
    }
    if (r) s.restaurant = r->number();
    // After the hour in which the restaurant was lost, or when the user looks at one of somebody else, the original crashes.
    if (!r || !s.company->restaurants().at<Restaurant>(s.restaurant)) {
        show_empty_plan(w);
        return;
    }
    const int32_t count = r->count_staff(kAll);
    // arrows, age, profession, performance, wage, scroll bar, dismissal
    constexpr int32_t kAboutPerson[] = {1103, 1104, 1324, 1326, 1325, 1319, 1322, 1320, 1321, 1105, 1151};
    for (const int32_t id : kAboutPerson) w.show(id, count > 0);
    show_treatment_price(w, g);
    char bonus[32];
    std::snprintf(bonus, sizeof bonus, "+%d $", kUsualBonus);
    w.set_button_text(kBonus, bonus);
    hide_all(w, kEnds, 2 * kTrades);
    w.hide_now(kActive);
    w.hide_now(kActiveName);
    w.show(kFace, count > 0);
    if (!count) {
        show_empty_plan(w);
        return;
    }
    if (s.marked == kNobody || !r->staff().at<Shift>(s.marked)) s.marked = 0;
    if (count <= kLines) {
        w.hide_now(kScrollBar);
        for (int32_t line = count; line < kLines; ++line) w.hide_now(kMarks + line);
        s.first = 0;
    } else {
        s.first = std::max(std::min(s.first, count - kLines), 0);
        set_scroll_bar(w, kScrollBar, count - kLines, s.first);
    }
    staff::show_plan(w, s.first);
    show_marked(w);
    show_moods(w, kMood, texts()[text_id::kStaffRating], [&](int32_t group) { return r->staff_rating(group); });
}
namespace {
namespace staff {
void on_button(Game& g, gui::Window& w, int32_t id, uint32_t value) {
    using Measure = Employee::Measure;
    if (staff::state().marked == kNobody && id < kHelp) return;
    leave_dialog(g);
    if (id == kHelp) {
        show_help(g, kHelpWasRead, "fi_personal.txt", texts()[text_id::kStaff], nullptr);
        return;
    }
    if (id == kHire) {
        if (g.played_city().count_applicants(Profession::Any) > 0) change_page(g, kHiringPage);
        else show_message(g, kHelpWasRead, texts()[text_id::kAttention], texts()[text_id::kNobodyLooksForWork], nullptr);
        return;
    }
    if (id == kLast || id == kNext) go_on(w, id == kLast ? -1 : 1);
    else if (id == kBonus) pay_bonus(w, g);
    else if (id == kDismiss) {
        char question[256];
        std::snprintf(question, sizeof question, texts()[text_id::kReallyDismiss], marked_shift()->employee->person()->name());
        ask(g, kDismissEmployee, texts()[text_id::kStaff], question, kNoAnswer, nullptr, -1, false);
    } else if (id == kActive) marked_shift()->employee->set_duty(value ? Duty::AnswerPhone : Duty::FetchStock);
    else if (id == kSkill || id == kSpeed || id == kCure) {
        Employee& e = *marked_shift()->employee;
        if (id == kSkill && e.skill() < 100) offer(g, kSkillCourse, text_id::kReallyTrain, course_price(g, e, Measure::TrainSkill));
        else if (id == kSpeed && e.speed() < 100) offer(g, kSpeedCourse, text_id::kReallyTrain, course_price(g, e, Measure::TrainSpeed));
        else if (id == kCure && e.health() < 100) offer(g, kTreatment, text_id::kReallyTreat, treatment_price(g).of(e.price_of(Measure::Treatment)));
    }
}
void on_answer(Game& g, gui::Window& w, int32_t id, uint32_t value) {
    using Measure = Employee::Measure;
    auto& s = staff::state();
    switch (id) {
    case kSkillCourse: pay_measure(w, g, Measure::TrainSkill); break;
    case kSpeedCourse: pay_measure(w, g, Measure::TrainSpeed); break;
    case kTreatment: pay_measure(w, g, Measure::Treatment); break;
    case kStaffHasChanged: if (g.shown_restaurant()) fill_again(w, g); break;
    case kOtherRestaurant:
        if (int32_t(value) == -1) break;
        if (Restaurant* const r = s.company->restaurants().at<Restaurant>(int32_t(value))) {
            s.restaurant = r->number();
            fill_again(w, g);
        }
        break;
    case kHourHasPassed: fill_again(w, g); break;
    case kDismissEmployee:
        restaurant().dismiss(marked_shift(), true);
        fill_again(w, g);
        break;
    default: break;
    }
}
} // namespace staff
} // namespace
void on_branch_staff_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    using namespace staff;
    Game& g = game();
    auto& s = staff::state();
    const bool is_shift = id >= kShifts && id < kShifts + kShiftSliders;
    const int32_t line = (id - kShifts) / kTrades;          // every line has a slider of each trade, one of them is shown
    const auto show_mark = [&] {
        hide_all(w, kMarks, kLines);
        w.show(kMarks + line, true);
    };
    switch (note) {
    case gui::Note::Button: staff::on_button(g, w, id, value); break;
    case gui::Note::Slider:                                 // was let go
        leave_dialog(g);
        if (id == kScrollBar) s.first = int32_t(value) / kLine;
        else if (is_shift) {
            Restaurant& r = restaurant();
            Shift* const shift = r.staff().at<Shift>(line + s.first);
            if (!shift) break;                              // was dismissed; the original crashes, also below
            shift->slot = (w.value_of(id) - 1) & (kSlots - 1);
            r.staff_changed();
        }
        break;
    case gui::Note::SliderChanged:
        leave_dialog(g);
        if (id == kScrollBar) staff::show_plan(w, int32_t(value) / kLine);
        else if (is_shift) {
            const int32_t slot = w.value_of(id), x = kPlanX + slot * kSlotWidth, y = kPlanY + line * kLineHeight;
            w.move(kLeftEnds + line, x + left_end(slot), y);
            w.move(kRightEnds + line, x + right_end(slot), y);
        }
        break;
    case gui::Note::SliderStart:
        leave_dialog(g);
        if (!is_shift || !restaurant().staff().at<Shift>(line + s.first)) break;
        show_mark();
        s.marked = line + s.first;
        show_marked(w);
        break;
    case gui::Note::Static: if (id == kFace) if (Shift* const shift = marked_shift()) show_person(g, *shift->employee->person()); break;
    case gui::Note::Answer: staff::on_answer(g, w, id, value); break;
    default: break;
    }
}

// ---- hiring ----------------------------------------------------------------------------------------------------------------
namespace {
namespace hiring {
enum { kLast = 1120, kNext, kHealth = 1125, kSkill, kSpeed = 1128, kMotivation, kPeople = 1130, kNames = 1160, kTradeWork = 1162, kHire = 1166, kMood = 1455,
       kAgeName = 1477, kWage = 1474, kAbility, kName, kTrade = 1478, kAge, kCounts = 1481, kFace = 8003, kBack = 8005, kPlan = 8008, kSliders = 8019,
       kEnds = 8027, kAtHome = 8036, kSendGuard = 8039, kHireGuard, kFree = 8042, kLevel = 8044, kPower = 8046, kAim = 8048, kArmour = 8050,
       kLastRestaurant = 8055, kRestaurant, kNextRestaurant, kTrades = 8100, kGuardTab = 8104 };
constexpr int32_t kApplicantTrades = 4, kGuards = 4;        // the button after those of the professions
// by Profession; the right end follows
constexpr int32_t kSlider[kApplicantTrades] = {8021, 8019, 8020, 8022}, kLeftEnd[kApplicantTrades] = {8033, 8027, 8031, 8029};
constexpr int32_t kMostStaff[kApplicantTrades] = {30, 1, 60, 90};
constexpr int32_t kLevelForManagers = 3, kLevelForGuards = 2;
constexpr int kFirstGroupOfStaff = 127;                     // phrases
constexpr gui::Colour kRed = 0x0000ff;

auto& state() { return branch_views().hiring; }
int32_t count(const Ptr<List>& l) { return l ? l->count : 0; }
void forget(Ptr<List>& applicants) {
    if (applicants) {
        applicants->clear();
        window_ports().remove(reinterpret_cast<Object*>(applicants.get()));
    }
    applicants = nullptr;
}
void find_applicants(Game& g) {
    for (int32_t i = 0; i < kApplicantTrades; ++i) {
        forget(state().applicants[i]);
        state().applicants[i] = g.played_city().applicants_for(Profession(i));
    }
}
void place_shift(gui::Window& w, int32_t end, int32_t slot) {
    int32_t x, y;
    w.position(kPlan, x, y);
    x += 2 + slot * kSlotWidth;
    w.move(end, x + left_end(slot), y);
    w.move(end + 1, x + right_end(slot), y);
}
// Guards have other values than staff, in the same place.
void show_elements(gui::Window& w, bool of_staff) {
    struct Range { int32_t first, count; };
    constexpr Range kOfStaff[] = {{kPeople, 4}, {kNames, 4}, {kCounts, 4}, {kPlan, 10}, {kSliders, 4}, {kHealth, 2}, {kSpeed, 2}, {kHire, 1}, {1472, 1},
        {kAbility, 1}, {kAgeName, 1}, {kAge, 1}, {kFace, 1}};
    constexpr Range kOfGuards[] = {{kSendGuard, 12}, {8035, 2}};
    for (const auto [first, n] : kOfStaff) of_staff ? show_all(w, first, n) : hide_all(w, first, n);
    if (!of_staff) hide_all(w, kEnds, 2 * kApplicantTrades);
    for (const auto [first, n] : kOfGuards) of_staff ? hide_all(w, first, n) : show_all(w, first, n);
}
void show_guard(gui::Window& w, Game& g) {
    Company& c = own_company(g);
    show_elements(w, false);
    const auto show_number = [&w](int32_t id, int32_t people) {
        w.set_text_colour(id, people ? kBlack : kRed);
        print(w, id, "%d", people);
    };
    show_number(kAtHome, c.headquarters() ? c.headquarters()->count_visitors(Role::Guard) : 0);
    show_number(kFree, count_unemployed(g, Role::Guard));
    print(w, kLevel, "%d", c.guard_level());
    constexpr int32_t kTraits[] = {kPower, kAim, kArmour};
    for (int32_t i = 0; i < 3; ++i) print(w, kTraits[i], "%d", c.trait(Role::Guard, Trait(i)));
    w.set_text(kTrade, texts()[text_id::kGuard]);
    print(w, kWage, "%d $", guard_wage(g.player(c.player())->talent(Talent::Guard)));
    w.set_text(kName, state().guard->name());
    if (guards_have_faces()) {
        w.show(kFace, true);
        program().portraits->show_guard(address_of(&w), kFace, *state().guard);
    }
    show_no_moods(w, kMood);
}
void show(gui::Window& w) {
    Game& g = game();
    auto& s = state();
    if (own_company(g).level() < kLevelForGuards) w.hide_now(kGuardTab);
    if (s.profession >= kGuards) {
        show_guard(w, g);
        return;
    }
    const Ptr<List>& all = s.applicants[s.profession];
    if (!all) {                                             // nobody looks for work; the original goes on with the one who was here before
        s.applicant = nullptr;
        return;
    }
    s.applicant = all->at<Applicant>(s.position);
    if (!s.applicant) {
        s.position = 0;
        s.applicant = all->at<Applicant>(0);
        if (!s.applicant) return;
    }
    Employee& e = *s.applicant->employee;
    const auto trade = int32_t(e.profession());
    show_elements(w, true);
    hide_all(w, kSliders, kApplicantTrades);
    hide_all(w, kEnds, 2 * kApplicantTrades);
    const int32_t slider = kSlider[trade], end = kLeftEnd[trade];
    w.show(slider, true);
    w.set_range(slider, 0, kSlots - 1, false);
    w.follow_slider(slider, true);
    w.set_value(slider, s.slot);
    w.show(end, true);
    w.show(end + 1, true);
    place_shift(w, end, s.slot);

    w.set_text(kName, e.person()->name());
    print(w, kAge, "%d", e.age());
    w.set_text(kTrade, texts()[kFirstTrade + trade]);
    print(w, kAbility, "%d", e.ability());
    print(w, kWage, "%d $", e.usual_wage(g.player(own_company(g).player()).get()));
    w.set_text(kTradeWork, texts()[kFirstTradeWork + trade]);
    for (const int32_t id : {kSkill, kSpeed, kHealth, kMotivation}) w.set_range(id, 0, 100, false);
    w.set_value(kSkill, e.skill());
    w.set_value(kSpeed, e.speed());
    w.set_value(kMotivation, e.motivation());
    w.set_value(kHealth, e.health());
    program().portraits->show(address_of(&w), kFace, e);
    int32_t ratings[kGuestGroups];
    rate_employee(e, ratings);
    show_moods(w, kMood, texts()[text_id::kWorkerRating], [&](int32_t group) { return ratings[group]; });
    constexpr Profession kCounted[] = {Profession::Cook, Profession::Waiter, Profession::ErrandBoy, Profession::Manager};
    for (int32_t i = 0; i < kApplicantTrades; ++i)
        print(w, kCounts + i, "%d", g.shown_restaurant() ? g.shown_restaurant()->count_staff(uint32_t(kCounted[i])) : 0);
}
void show_restaurant_name(gui::Window& w, Restaurant& r) { w.set_button_text(kRestaurant, r.name()); }
void change_restaurant(gui::Window& w, Game& g, Restaurant* r) {
    g.shown_restaurant() = r;
    window_ports().sound().choose_music();
    show_restaurant_name(w, *r);
    fill_hire_staff(w, false);
}
void tell(Game& g, int title, int text) { show_message(g, kHelpWasRead, texts()[title], texts()[text], nullptr); }
// The button stays up, and the one of the trade that is shown goes down again.
void refuse_guards(gui::Window& w, Game& g, int32_t button) {
    w.press(button, false);
    w.press(kTrades + state().profession, true);
    tell(g, text_id::kAttention, text_id::kNoGuardIsFree);
}
void turn_over(gui::Window& w, Game& g, int32_t button) {
    auto& s = state();
    if (s.profession < kGuards) {
        const Ptr<List>& all = s.applicants[s.profession];
        if (!all) return;
        s.position += button == kLast ? -1 : 1;
        if (s.position < 0) s.position = all->count - 1;
        else if (s.position >= all->count) s.position = 0;
    } else {                                                // the same order for both arrows
        Person* const next = applicant_after(g, *s.guard);
        if (!next) {
            refuse_guards(w, g, button);
            return;
        }
        s.guard = next;
    }
    show(w);
}
void hire(gui::Window& w, Game& g) {
    auto& s = state();
    Employee& e = *s.applicant->employee;
    Restaurant& r = *g.shown_restaurant();
    const Profession trade = e.profession();
    if (r.count_staff(uint32_t(trade)) >= kMostStaff[size_t(trade)]) {
        char text[256];
        std::snprintf(text, sizeof text, texts()[text_id::kNoMoreStaffInRestaurant], texts()[kFirstGroupOfStaff + int(trade)]);
        show_message(g, kHelpWasRead, texts()[text_id::kAttention], text, nullptr);
        return;
    }
    // Whoever is refused below has left the labour market already.
    if (!g.played_city().remove_applicant(&e) || !e.person()->figure()) return tell(g, text_id::kAttention, text_id::kHasContractAlready);
    if (trade == Profession::Manager && g.played_city().headquarters_level()[own_company(g).number()] < kLevelForManagers)
        return tell(g, text_id::kHireStaff, text_id::kManagerNeedsHeadquarters);
    constexpr int32_t kNeedsCook = 3, kNeedsOthers = 4;     // steps of the tutorial
    if (tutorial_waits_at(g, kNeedsCook)) {
        if (trade != Profession::Cook) return tell(g, text_id::kAttention, text_id::kHireCook);
        finish_tutorial_step(g);
    }
    r.hire(reinterpret_cast<Shift*>(s.applicant.get()), uint32_t(trade), (s.slot - 1) & (kSlots - 1));  // both begin with the employee
    window_ports().sound().greet(int32_t(role_of(trade)), e.person()->is_man());
    if (tutorial_waits_at(g, kNeedsOthers) && r.count_staff(uint32_t(Profession::Waiter)) > 0 && r.count_staff(uint32_t(Profession::ErrandBoy)) > 1)
        finish_tutorial_step(g);
    fill_hire_staff(w, false);
}
void hire_guard(gui::Window& w, Game& g) {
    auto& s = state();
    if (!s.guard) return;
    if (s.guard->hired_by() != -1) return tell(g, text_id::kAttention, text_id::kSomebodyWasFaster);
    Person* const next = applicant_after(g, *s.guard);
    own_company(g).hire(s.guard->id(), Role::Guard);
    s.guard = next;
    if (count_unemployed(g, Role::Guard) >= 1) return show(w);
    tell(g, text_id::kAttention, text_id::kNoGuardIsFree);
    s.profession = 0;
    fill_hire_staff(w, false);
}
} // namespace hiring
} // namespace
void fill_hire_staff(gui::Window& w, bool speaks) {
    using namespace hiring;
    Game& g = game();
    auto& s = hiring::state();
    Person* const chosen = g.shown_person().get();
    if (chosen && speaks) {
        const Profession trade = g.staff().at<Employee>(chosen->employee())->profession();
        window_ports().sound().say(int32_t(role_of(trade)), sentence::kApplies, chosen->is_man());
        s.profession = int32_t(trade);
    }
    branch_ports().at_end(w, PageEnd::HireStaff);
    w.remove_groups();
    w.add_group(gui::Group::Kind::OneDown, std::array<int32_t, 5>{kTrades, kTrades + 1, kTrades + 2, kTrades + 3, kGuardTab});
    if (g.view() == Game::RestaurantView) hide_all(w, kLastRestaurant, 3);
    else {
        if (!g.shown_restaurant() || g.shown_restaurant()->company() != g.own_player_company()) {
            g.shown_restaurant() = own_company(g).restaurants().at<Restaurant>(0);
            window_ports().sound().choose_music();
        }
        if (g.shown_restaurant()) show_restaurant_name(w, *g.shown_restaurant());   // none: the original crashes
        w.hide_now(kBack);
    }
    if (own_company(g).level() < kLevelForGuards && s.profession == kGuards) s.profession = 0;
    find_applicants(g);
    if (chosen) {
        const auto* const e = g.staff().at<Employee>(chosen->employee());
        s.position = 0;
        if (s.profession < kGuards) if (const List* const all = s.applicants[s.profession].get())
            for (int32_t i = 0; i < all->count; ++i) if (all->at<Applicant>(i)->employee.get() == e) {
                s.position = i;
                break;
            }
    }
    if (s.profession < kGuards && !count(s.applicants[s.profession])) {
        for (int32_t i = 0; i < kApplicantTrades; ++i) if (count(s.applicants[i])) {
            s.profession = i;
            s.position = 0;
            break;
        }
    }
    w.press(kTrades + s.profession, true);
    hiring::show(w);
}
void forget_applicant(Applicant& a) {
    auto& s = hiring::state();
    if (s.applicant.get() == &a) s.applicant = nullptr;
    for (int32_t i = 0; i < hiring::kApplicantTrades; ++i) if (s.applicants[i]) s.applicants[i]->remove_item(address_of(&a));
}
void end_hire_staff() { for (int32_t i = 0; i < hiring::kApplicantTrades; ++i) hiring::forget(hiring::state().applicants[i]); }
void on_hire_staff_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    using namespace hiring;
    Game& g = game();
    auto& s = hiring::state();
    const List& restaurants = own_company(g).restaurants();
    if (!restaurants.live && id != kHelp) return;           // there is nowhere to work; the original crashes
    switch (note) {
    case gui::Note::Button:
        switch (id) {
        case kLast: case kNext: turn_over(w, g, id); break;
        case kHire:
            if (s.applicant) hiring::hire(w, g);
            else fill_hire_staff(w, false);                 // see forget_applicant(): somebody else is shown
            break;
        case kHireGuard: hire_guard(w, g); break;
        case kSendGuard:
            if (g.rivals()->place_guard(own_company(g), *g.shown_restaurant())) hiring::show(w);
            else tell(g, text_id::kAttention, text_id::kNoGuardAtHeadquarters);
            break;
        case kBack: change_page(g, kStaffPage); break;
        case kLastRestaurant: change_restaurant(w, g, restaurants.at<Restaurant>(restaurant_before(g, g.shown_restaurant()->number(), true))); break;
        case kNextRestaurant: change_restaurant(w, g, restaurants.at<Restaurant>(restaurant_after(g, g.shown_restaurant()->number(), true))); break;
        case kRestaurant: {
            List& choices = *new_choices();
            for (int32_t i = 0, n = restaurants.count; i < n; ++i) {
                auto& r = *restaurants.at<Restaurant>(i);
                add_choice(choices, r.name(), uint32_t(r.number()));
            }
            choose_from_list(g, kRestaurantWasChosen, texts()[text_id::kHireStaff], texts()[text_id::kChooseRestaurant], &choices, 0, &w);
            break;
        }
        case kTrades: case kTrades + 1: case kTrades + 2: case kTrades + 3:
            find_applicants(g);
            if (!count(s.applicants[id - kTrades])) {
                w.press(id, false);
                w.press(kTrades + s.profession, true);
                break;
            }
            s.position = 0;
            s.profession = id - kTrades;
            hiring::show(w);
            break;
        case kGuardTab:
            s.guard = find_unemployed(g, Role::Guard);
            if (!s.guard) {
                refuse_guards(w, g, id);
                break;
            }
            s.profession = kGuards;
            s.position = 0;
            hiring::show(w);
            break;
        case kHelp: show_help(g, kHelpWasRead, "fi_personal_arbeitsmarkt.txt", texts()[text_id::kStaff], nullptr); break;
        default: break;
        }
        break;
    case gui::Note::Slider: s.slot = int32_t(value); break;
    case gui::Note::SliderChanged: if (s.applicant) place_shift(w, kLeftEnd[size_t(s.applicant->employee->profession())], int32_t(value)); break;
    case gui::Note::Answer:
        if (id == kOtherRestaurant && chosen_restaurant(g, value)) fill_hire_staff(w, false);
        else if (id == kRestaurantWasChosen) if (Restaurant* const r = restaurants.at<Restaurant>(g.dialog_value())) change_restaurant(w, g, r);
        break;
    default: break;
    }
}
} // namespace pc2::sim
