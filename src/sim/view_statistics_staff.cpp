// The statistics about the staff of a restaurant: everybody's shift, data and development, and what can be done for him.
#include <algorithm>
#include <cstdio>
#include "sim/city.h"
#include "sim/employee.h"
#include "sim/game_queries.h"
#include "sim/gui_press.h"
#include "sim/portraits.h"
#include "sim/restaurant.h"
#include "sim/stream.h"
#include "sim/text_numbers.h"
#include "sim/view_pages_town.h"
#include "sim/view_town_internal.h"

namespace pc2::sim {
namespace {
enum { kBefore = 1103, kNext, kScrollBar, kFirstValue = 1106, kMotivation = 1111, kShiftArea = 1114, kQualification = 1138, kDismissButton = 1151,
    kTrainSkillButton,
       kTrainSpeedButton = 1155, kBonusButton, kCureButton, kMoods = 1304, kFirstRow = 1327, kOtherQualification = 1400, kFirstLight = 1405,
       kAnswersPhone = 5000, kAnswersPhoneText, kFirstSlider = 6000, kSlidersEnd = 6028, kSprites = 6028, kFirstMark = 6036, kHelp = 8000, kPortrait = 8019,
       kRestaurantBefore = 8030, kRestaurantName, kRestaurantNext, kEnter = 8034 };
constexpr int32_t kRows = 7, kSlidersOfRow = 4;             // one slider for each profession, on the same place
constexpr int32_t kLeftPictures = 50'000, kRightPictures = 51'000; // ids of new pictures at the ends of the sliders
constexpr int32_t kNobody = -1;
constexpr int32_t kLevelForTraining = 2;                    // of the headquarters
constexpr int32_t kDutyName = 584, kQualificationName = 588, kStaffTitle = 307, kPrice = 84, kStaffRating = 1668; // phrases
constexpr int32_t kTreatmentPrice = 500, kBonus = 50;
constexpr int32_t kPortraits[kRows] = {8020, 8021, 8023, 8022, 8025, 8024, 8026};
constexpr struct { int32_t canvas, limit, end; } kGraphs[kRows] = {{1412, 1419, 1420}, {1413, 1421, 1422}, {1415, 1423, 1425}, {1414, 1424, 1426},
    {1418, 1427, 1429}, {1417, 1428, 1430}, {1416, 1431, 1432}};
enum RowText { kFrame, kAbilityTitle, kWageTitle, kWage, kAbility, kName, kAgeTitle, kDuty, kAge, kTextsOfRow }; // ids from kFirstRow on, for each row

auto& state() { return town_view_state().staff; }
PriceRule course_price(Game& g) { return {missions(g).free_courses(), missions(g).dear_courses()}; }
PriceRule treatment_price(Game& g) { return {missions(g).free_treatments(), missions(g).dear_treatments()}; }
Restaurant* shown_restaurant() { return state().company->restaurants().at<Restaurant>(state().restaurant); }
Shift* shift(Restaurant& r, int32_t position) { return r.staff().at<Shift>(position); }
Employee& shown_employee() { return *shift(*shown_restaurant(), state().employee)->employee; }
bool can_be_trained(Game& g, Company& c, Restaurant& r) { return g.city(r.city())->headquarters_level()[c.number()] >= kLevelForTraining; }

void draw_development(Game& g, gui::Window& w, Employee* e, int32_t row) {
    constexpr Colour kColours[Employee::kHistories] = {0x0000f8, 0x20f800, 0x00b0f8, 0xf80008, 0xd800f8};
    constexpr int32_t kEdge = 3, kNonsense = 1000;
    const auto& ids = kGraphs[row];
    gui::Canvas& c = canvas(w, ids.canvas);
    c.clear();
    if (!e) return c.redraw();
    const int32_t played = g.clock().days;
    if (!played) {
        for (const int32_t id : {ids.limit, ids.end}) show_phrase(w, id, kBlank);
        return show_no_data(c, *state().font);
    }
    const Quarters quarters(played);
    c.round_brush(0, 3);                                    // as in the original, which never deletes it either
    const int32_t width = c.size().width - kEdge, height = c.size().height - kEdge;
    const float step = float(double(width) / quarters.count()), scale = float(height * double(0.01f));
    w.set_text(ids.limit, "100.00");
    print(w, ids.end, "%d/%d", g.clock().shown_quarter + 1, g.clock().year);
    for (int32_t line = 0; line < Employee::kHistories; ++line) {
        const float begin = quarters.first ? float(height - e->history_or_sum(line, quarters.first - 1) * double(scale))
                                           : float(height - truncate(e->history_or_sum(line, 0) * double(scale)));
        draw_curve(c, height, step, 2, begin, quarters.first, quarters.end, kColours[line], [&](int32_t quarter) {
            const int32_t value = e->history_or_sum(line, quarter);
            return value > kNonsense || value < -kNonsense ? 0.0 : value * double(scale);
        });
    }
}
void show_row(Game& g, gui::Window& w, int32_t row, Employee* e) {
    const int32_t first = kFirstRow + row * kTextsOfRow;
    w.show(kPortraits[row], e != nullptr);
    if (e) {
        program().portraits->show(address_of(&w), kPortraits[row], *e);
        w.set_feels_mouse(kPortraits[row], 1);
    } else hide_all(w, {first + kFrame, kGraphs[row].limit, kGraphs[row].end});
    const auto show = [&](RowText t, const char* text) { w.set_text(first + t, e ? text : texts()[kBlank]); };
    const auto show_value = [&](RowText t, int32_t value) {
        if (e) show_number(w, first + t, value);
        else show_phrase(w, first + t, kBlank);
    };
    show(kName, e ? e->person()->name() : "");
    show(kAgeTitle, texts()[text_id::kAge]);
    show_value(kAge, e ? e->age() : 0);
    show(kDuty, e ? texts()[kDutyName + int32_t(e->profession())] : "");
    show(kAbilityTitle, texts()[text_id::kPerformance]);
    show_value(kAbility, e ? e->ability() : 0);
    show(kWageTitle, texts()[text_id::kSalary]);
    show_value(kWage, e ? e->wage() : 0);
    draw_development(g, w, e, row);
}
void show_rows(Game& g, gui::Window& w) {
    Restaurant& r = *shown_restaurant();
    const int32_t count = std::min(r.count_staff(kAll), kRows);
    const auto light = [&](gui::PressState how) { w.tell(kFirstLight + state().marked_row, gui::Kind::Button, gui::Message::SetExactState, int32_t(how)); };
    if (state().marked_row != -1) light(gui::PressState::Up);
    for (int32_t row = 0; row < count; ++row) {
        if (state().first + row == state().employee) {
            state().marked_row = row;
            light(gui::PressState::UpHover);
        }
        show_row(g, w, row, shift(r, state().first + row)->employee.get());
    }
}
void remove_shift_pictures(gui::Window& w) {
    for (int32_t row = 0; row < kRows; ++row) for (const int32_t id : {kLeftPictures + row, kRightPictures + row}) if (w.find(id)) w.remove(id);
}
void show_everything_about(Game& g, gui::Window& w) {       // the shown employee
    show_employee(w, *state().company, state().restaurant, true, state().employee);
    show_rows(g, w);
}
void turn(Game& g, gui::Window& w, int32_t step) {
    const int32_t count = shown_restaurant()->count_staff(kAll);
    int32_t& now = state().employee;
    now += step;
    if (now == -1) now = count - 1;
    else if (now == count) now = 0;
    show_employee(w, *state().company, state().restaurant, true, now);
    if (count > kRows) state().first = std::min(now, count - kRows);
    w.set_value(kScrollBar, state().first * kSliderStep);
    show_shifts(w, state().first, *state().company, state().restaurant, now);
    show_rows(g, w);
}
void turn_restaurants(Game& g, gui::Window& w, int32_t (*next)(Game&, int32_t, bool)) {
    if (state().company->restaurants().live < 1) return;
    state().restaurant = next(g, state().restaurant, true);
    Restaurant& r = *shown_restaurant();
    show_restaurant(g, r);
    w.set_button_text(kRestaurantName, r.name());
    fill_staff_statistics(w);
    tell_main_window(g, kOtherRestaurant, uint32_t(r.number()));
}
void list_restaurants(Game& g) {
    const List& all = state().company->restaurants();
    if (all.live < 1) return;
    List* const lines = list_of_restaurants(*state().company);
    choose_from_list(g, kRestaurantWasChosen, texts()[text_id::kChooseRestaurant], texts()[kBlank], lines, all.position_of(address_of(shown_restaurant())),
        nullptr);
}
void ask_for_measure(Game& g, int32_t answer, int32_t phrase, Employee::Measure m, const PriceRule& rule) {
    char text[256];
    std::snprintf(text, sizeof text, texts()[phrase], rule.applied_to(shown_employee().price_of(m)));
    question(g, answer, kStaffTitle, text);
}
bool pay_for(Game& g, gui::Window& w, Employee::Measure m, const PriceRule& rule) {
    constexpr int32_t kTraining = 11;                       // expense
    Employee& e = shown_employee();
    const int32_t price = rule.applied_to(e.price_of(m));
    if (!shown_restaurant()->spend(kTraining, float(price), true, -1)) {
        refuse(g, kAttention, kNoMoney);
        return false;
    }
    e.apply(m);
    rule.use_up();
    show_everything_about(g, w);
    return true;
}
void give_bonus(Game& g, gui::Window& w) {
    Employee& e = shown_employee();
    if (e.motivation() >= 100) return;
    constexpr Expense kWages[int(Profession::Count)] = {Expense::Cooks, Expense::Managers, Expense::Waiters, Expense::Helpers};
    if (!state().company->pay(kWages[int(e.profession())], kBonus, true, kAll)) return refuse(g, kAttention, kNoMoney);
    e.apply(Employee::Measure::Bonus);
    w.set_value(kMotivation, e.motivation());
    show_rows(g, w);
}
void on_button(Game& g, gui::Window& w, int32_t id) {
    if (state().employee == kNobody && id < kHelp) return;
    if (g.dialog()) close_dialog(g);
    switch (id) {
    case kBefore: turn(g, w, -1); break;
    case kNext: turn(g, w, 1); break;
    case kDismissButton: {
        char text[256];
        std::snprintf(text, sizeof text, texts()[text_id::kReallyDismiss], shown_employee().person()->name());
        question(g, kDismissEmployee, kStaffTitle, text);
        break;
    }
    case kTrainSkillButton:
        if (shown_employee().skill() < 100) ask_for_measure(g, kSkillCourse, text_id::kReallyTrain, Employee::Measure::TrainSkill, course_price(g));
        break;
    case kTrainSpeedButton:
        if (shown_employee().speed() < 100) ask_for_measure(g, kSpeedCourse, text_id::kReallyTrain, Employee::Measure::TrainSpeed, course_price(g));
        break;
    case kCureButton:
        if (shown_employee().health() < 100) ask_for_measure(g, kTreatment, text_id::kReallyTreat, Employee::Measure::Treatment, treatment_price(g));
        break;
    case kBonusButton: give_bonus(g, w); break;
    case kHelp: help(g, "sk_personal.txt", kStaffTitle); break;
    case kRestaurantBefore: turn_restaurants(g, w, restaurant_before); break;
    case kRestaurantName: list_restaurants(g); break;
    case kRestaurantNext: turn_restaurants(g, w, restaurant_after); break;
    case kEnter: if (Restaurant* const r = shown_restaurant()) tell_main_window(g, kEnterRestaurant, address_of(r)); break;
    default: break;
    }
}
void move_shift_pictures(gui::Window& w, int32_t slider) {
    constexpr int32_t kSlot = 20, kRow = 10, kTop = 443;    // pixels
    const int32_t row = (slider - kFirstSlider) / kSlidersOfRow, slot = w.value_of(slider), y = kTop + row * kRow;
    move(w, kLeftPictures + row, slot * kSlot + (slot < 1 ? 750 : 590), y);
    move(w, kRightPictures + row, slot * kSlot + (slot < 7 ? 630 : 470), y);
}
} // namespace

// marked: whose bar gets a frame. Every shift lasts from one quarter of a day to the next but one, and may go past midnight.
void show_shifts(gui::Window& w, int32_t first, Company& c, int32_t restaurant, int32_t marked) {
    constexpr int32_t kSlots = 8, kSlot = 20, kRow = 10;    // pixels
    struct Bar { int32_t slider, left, right; };            // from kSprites on: the pictures of both ends
    constexpr Bar kBars[int(Profession::Count)] = {{2, 6, 7}, {0, 0, 1}, {1, 4, 5}, {3, 2, 3}};
    Restaurant* const r = c.restaurants().at<Restaurant>(restaurant);
    int32_t count = r ? r->count_staff(kAll) : 0;
    for (int32_t id = kFirstSlider; id < kSlidersEnd; ++id) w.hide_now(id);
    remove_shift_pictures(w);
    if (count <= kRows) first = 0;
    count = std::min(count, kRows);
    const auto sprite = [&](int32_t picture) {
        return from_address<gui::PictureRef>(w.tell(kSprites + picture, gui::Kind::Picture, gui::Message::GetPicture))->sprite.get();
    };
    for (int32_t row = 0; row < count; ++row) {
        if (first + row == marked) w.show(kFirstMark + row, true);
        else w.hide_now(kFirstMark + row);
        const Shift& s = *shift(*r, first + row);
        const int32_t slot = (s.slot + 1) & (kSlots - 1);
        int32_t x, y;
        place_of(w, kShiftArea, x, y);
        x += 1 + slot * kSlot;
        y += 1 + row * kRow;
        const Bar& bar = kBars[int(s.employee->profession())];
        const int32_t slider = kFirstSlider + row * kSlidersOfRow + bar.slider;
        Sprite *const left = sprite(bar.left), *const right = sprite(bar.right);
        w.show(slider, true);
        w.set_range(slider, 0, kSlots - 1, false);
        w.set_value(slider, slot);
        w.add_sprite(kLeftPictures + row, slot ? x - kSlot : x + 7 * kSlot, y, left, false);
        w.add_sprite(kRightPictures + row, slot < kSlots - 1 ? x + kSlot : x - 7 * kSlot, y, right, false);
        for (const int32_t id : {kLeftPictures + row, kRightPictures + row}) w.put_at(id, w.count - 1);
        for (const int32_t id : {kLeftPictures + row, kRightPictures + row}) w.set_feels_mouse(id, 0);
    }
}
void show_employee(gui::Window& w, Company& company, int32_t restaurant, bool in_statistics, int32_t position) {
    constexpr int32_t kOtherPage = 7894;                    // what the ids are larger there
    enum { kWageText = 1321, kAbilityText, kNameText, kDutyText = 1325, kAgeText, kOtherPortrait = 9010 };
    Game& g = game();
    Restaurant& workplace = *company.restaurants().at<Restaurant>(restaurant);
    Employee& employee = *shift(workplace, position)->employee;
    const int32_t profession = int32_t(employee.profession());
    if (!in_statistics) {
        w.set_text(kNameText, employee.person()->name());
        show_number(w, kAgeText, employee.age());
        show_phrase(w, kDutyText, kDutyName + profession);
        show_number(w, kAbilityText, employee.ability());
        show_number(w, kWageText, employee.wage());
    }
    show_phrase(w, kQualification, kQualificationName + profession);
    if (in_statistics) show_phrase(w, kOtherQualification, kQualificationName + profession);
    const bool is_errand_boy = employee.profession() == Profession::ErrandBoy;
    if (is_errand_boy) {
        w.hide_now(kTrainSkillButton);
        w.press(kAnswersPhone, employee.duty() == Duty::AnswerPhone);
        show_all(w, {kAnswersPhone, kAnswersPhoneText});
    } else {
        w.show(kTrainSkillButton, true);
        hide_all(w, {kAnswersPhone, kAnswersPhoneText});
    }
    // For each value a slider with what is still to come, and one with what it is now.
    const int32_t first = kFirstValue + (in_statistics ? 0 : kOtherPage);
    const int32_t values[] = {employee.skill(), employee.speed(), employee.motivation(), employee.health()};
    for (int32_t i = 0; i < 4; ++i) {
        w.set_range(first + i * 2 + 1, 0, 100, false);
        w.set_range(first + i * 2, 0, 100, false);
        w.set_value(first + i * 2 + 1, values[i]);
        w.set_value(first + i * 2, values[i] + employee.pending(Employee::Value(i)));
    }
    const int32_t portrait = in_statistics ? int32_t(kPortrait) : int32_t(kOtherPortrait);
    program().portraits->show(address_of(&w), portrait, employee);
    w.set_feels_mouse(portrait, 1);
    if (!employee.is_stable()) hide_all(w, {kTrainSkillButton, kTrainSpeedButton, kCureButton});
    else {
        if (!is_errand_boy) w.show(kTrainSkillButton, true);
        show_all(w, {kTrainSpeedButton, kCureButton});
    }
    if (!can_be_trained(g, company, workplace)) hide_all(w, {kTrainSkillButton, kTrainSpeedButton, kBonusButton, kCureButton});
}

void fill_staff_statistics(gui::Window& w) {
    constexpr int32_t kNoRestaurant = 29;
    Game& g = game();
    auto& s = state();
    town_view_ports().at_end(w, TownViewPorts::Page::Staff);
    load_graph_font(s.font);
    s.company = &own_company(g);
    s.first = 0;
    show_phrase(w, kAnswersPhoneText, text_id::kActive);
    char price[32];
    std::snprintf(price, sizeof price, texts()[kPrice], treatment_price(g).applied_to(kTreatmentPrice));
    w.set_button_text(kCureButton, price);
    std::snprintf(price, sizeof price, "+%d $", kBonus);
    w.set_button_text(kBonusButton, price);
    for (int32_t id = kFirstSlider; id < kSlidersEnd; ++id) w.follow_slider(id, true);
    if (Restaurant* const shown = g.shown_restaurant().get()) s.restaurant = shown->number();
    Restaurant* chosen = s.restaurant == -1 ? nullptr : shown_restaurant();
    if (!chosen && s.company->restaurants().live > 0) {
        s.restaurant = 0;
        chosen = shown_restaurant();
    }
    const int32_t count = chosen ? chosen->count_staff(kAll) : 0;
    w.set_button_text(kRestaurantName, chosen ? chosen->name() : texts()[kNoRestaurant]);
    show_all(w, {kBefore, kNext, 1324, 1326, 1325, 1319, 1322, 1320, 1321, kScrollBar, kDismissButton}, count > 0);
    for (int32_t row = 0; row < kRows; ++row) w.show(kFirstRow + row * kTextsOfRow, count > 0);
    hide_range(w, kSprites, kFirstMark);
    for (int32_t row = 0; row < kRows; ++row) w.set_feels_mouse(kFirstLight + row, 0);
    hide_all(w, {kAnswersPhone, kAnswersPhoneText});
    w.show(kPortrait, count > 0);
    if (!count) {
        remove_shift_pictures(w);
        hide_range(w, kFirstSlider, kSlidersEnd);
        hide_range(w, kFirstMark, kFirstMark + kRows);
        for (int32_t i = 0; i < 4; ++i) {
            w.set_range(kFirstValue + i * 2 + 1, 0, 100, false);
            w.set_value(kFirstValue + i * 2 + 1, 0);
        }
        s.employee = kNobody;
        for (const int32_t id : {kQualification, kOtherQualification}) show_phrase(w, id, text_id::kQualifications);
        for (int32_t row = 0; row < kRows; ++row) show_row(g, w, row, nullptr);
        for (int32_t group = 0; group < kGuestGroups; ++group) show_mood(w, kMoods, group, 0, nullptr);
        return;
    }
    if (s.employee == kNobody || !shift(*chosen, s.employee)) s.employee = 0;
    if (count > kRows) {
        if (s.employee >= 0) s.first = s.employee;
        s.first = std::min(s.first, count - kRows);
        set_scroll_bar(w, kScrollBar, count - kRows, s.first);
    } else {
        w.hide_now(kScrollBar);
        for (int32_t row = count; row < kRows; ++row) {
            show_row(g, w, row, nullptr);
            w.hide_now(kFirstMark + row);
        }
    }
    show_shifts(w, s.first, *s.company, s.restaurant, s.employee);
    show_rows(g, w);
    show_employee(w, *s.company, s.restaurant, true, s.employee);
    for (int32_t group = 0; group < kGuestGroups; ++group) show_mood(w, kMoods, group, chosen->staff_rating(group), texts()[kStaffRating]);
    if (!can_be_trained(g, *s.company, *chosen))
        hide_all(w, {kAnswersPhone, kAnswersPhoneText, kTrainSkillButton, kTrainSpeedButton, kBonusButton, kCureButton});
}
void end_staff_statistics() { release(state().font); }

namespace {
void on_answer(Game& g, gui::Window& w, int32_t id, uint32_t value) {
    auto& s = state();
    switch (id) {
    case kSkillCourse: pay_for(g, w, Employee::Measure::TrainSkill, course_price(g)); break;
    case kSpeedCourse: pay_for(g, w, Employee::Measure::TrainSpeed, course_price(g)); break;
    case kTreatment:
        if (pay_for(g, w, Employee::Measure::Treatment, treatment_price(g))) {
            char price[32];
            std::snprintf(price, sizeof price, texts()[kPrice], treatment_price(g).applied_to(kTreatmentPrice));
            w.set_button_text(kCureButton, price);
        }
        break;
    case kRestaurantWasChosen: {
        if (g.dialog_value() == -1) break;
        Restaurant* const r = s.company->restaurants().at<Restaurant>(g.dialog_value());
        if (!r) {
            w.set_button_text(kRestaurantName, texts()[text_id::kNoRestaurants]);
            break;
        }
        show_restaurant(g, *r);
        s.restaurant = r->number();
        fill_staff_statistics(w);
        tell_main_window(g, kOtherRestaurant, uint32_t(r->number()));
        break;
    }
    case kOtherRestaurant: {
        if (int32_t(value) == -1) break;
        Restaurant* const r = s.company->restaurants().at<Restaurant>(int32_t(value));
        if (!r) {
            w.set_button_text(kRestaurantName, texts()[text_id::kNoRestaurants]);
            break;
        }
        s.restaurant = r->number();
        fill_staff_statistics(w);
        break;
    }
    case kDismissEmployee: {
        Restaurant& r = *shown_restaurant();
        r.dismiss(shift(r, s.employee), 0);
        if (--s.employee == -1) s.employee = r.count_staff(kAll) - 1;
        fill_staff_statistics(w);
        break;
    }
    case kDayHasPassed: case kHourHasPassed: fill_staff_statistics(w); break;
    default: break;
    }
}
} // namespace

void on_staff_statistics_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    Game& g = game();
    auto& s = state();
    const bool is_shift = id >= kFirstSlider && id < kSlidersEnd;
    const int32_t row = (id - kFirstSlider) / kSlidersOfRow;
    if ((note == gui::Note::Slider || note == gui::Note::SliderChanged || note == gui::Note::SliderStart) && g.dialog()) close_dialog(g);
    // The restaurant was given up while the page is open. What is about one of its employees does nothing then; the original crashes.
    const bool is_measure = id == kSkillCourse || id == kSpeedCourse || id == kTreatment || id == kDismissEmployee;
    if (!shown_restaurant() && (is_shift || note == gui::Note::Static || (note == gui::Note::Button && id < kHelp)
        || (note == gui::Note::Answer && is_measure))) return;
    // Or somebody was dismissed. The page then shows who is still there, as it would when it is opened.
    const auto somebody_is_gone = [&](Restaurant& r) {
        const int32_t count = r.count_staff(kAll);
        return (is_shift && !shift(r, s.first + row)) || (s.employee != kNobody && (!shift(r, s.employee) || s.first + std::min(count, kRows) > count));
    };
    if (shown_restaurant() && somebody_is_gone(*shown_restaurant())) {
        fill_staff_statistics(w);
        if (note != gui::Note::Answer || is_measure) return;
    }
    if (note == gui::Note::Answer && is_measure && !shift(*shown_restaurant(), s.employee)) return;     // the question was about somebody who is gone
    switch (note) {
    case gui::Note::Button: on_button(g, w, id); break;
    case gui::Note::Slider:
        if (id == kScrollBar) s.first = int32_t(value) / kSliderStep;
        else if (is_shift) {
            Restaurant& r = *shown_restaurant();
            shift(r, s.first + row)->slot = (w.value_of(id) - 1) & 7;
            r.staff_changed();
        }
        break;
    case gui::Note::SliderChanged:
        if (id == kScrollBar) show_shifts(w, int32_t(value) / kSliderStep, *s.company, s.restaurant, s.employee);
        else if (is_shift) move_shift_pictures(w, id);
        break;
    case gui::Note::SliderStart:
        if (!is_shift) break;
        for (int32_t i = 0; i < kRows; ++i) w.hide_now(kFirstMark + i);
        w.show(kFirstMark + row, true);
        s.employee = s.first + row;
        show_everything_about(g, w);
        break;
    case gui::Note::Static: {                               // a portrait
        const auto show = [&](int32_t position) { if (Shift* const who = shift(*shown_restaurant(), position)) show_person(g, *who->employee->person()); };
        if (id == kPortrait) show(s.employee);
        for (int32_t i = 0; i < kRows; ++i) if (id == kPortraits[i]) show(s.first + i);
        break;
    }
    case gui::Note::Answer: on_answer(g, w, id, value); break;
    default: break;
    }
}
void save_staff_statistics(Writer& out) { out.put(state().restaurant); }
void load_staff_statistics(Reader& in) { in.get(state().restaurant); }
} // namespace pc2::sim
