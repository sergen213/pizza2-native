// Pages of a restaurant of the user: general information, balance, manager, extension.
#include "sim/branch_views.h"
#include "sim/building.h"
#include "sim/city.h"
#include "sim/gui_menu.h"
#include "sim/rounding.h"
#include "sim/sound.h"
#include "sim/texts.h"
#include "sim/view_tools.h"
#include "sim/window_events.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace { BranchPorts* g_ports; }
void set_branch_ports(BranchPorts& p) { g_ports = &p; }
BranchPorts& branch_ports() { return *g_ports; }

namespace {
constexpr int32_t kHelp = 8000;                             // the button of all pages
constexpr int32_t kSoldRestaurants = 20;                    // as Income of a company
}

// ---- extension -------------------------------------------------------------------------------------------------------
void fill_branch_expansion(gui::Window& w) {
    constexpr int32_t kMood = 1250;
    branch_ports().show_extension_price(w);
    Restaurant& r = *game().shown_restaurant();
    show_moods(w, kMood, texts()[1666], [&](int32_t group) { return r.room_rating(group); });
}
static void extend(Game& g, Restaurant& r) {
    const int32_t size = r.size();
    Missions& m = missions(g);
    const ChangedPrice price{m.cheap_extension(), m.dear_extension(), 50};
    if (!r.spend(int(Expense::Building), float(price.of(g.city(r.city())->extension_cost(Work::Restaurant, size))), true, kAll)) {
        show_too_expensive(g);
        return;
    }
    price.use();
    r.request_change(Restaurant::Enlarge);
    r.building()->price() = size;                           // looks wrong, but the price of a rented or bought house is not asked for
    branch_ports().note(m, BranchPorts::Task::ExtendRestaurant);
    if (size == 1) branch_ports().note(m, BranchPorts::Task::LargestRestaurant);
    g.main_window()->notify(kRestaurantCloses, gui::Note::Answer);
}
void on_branch_expansion_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    enum { kExtend = 1103 };
    Game& g = game();
    if (note == gui::Note::Button) {
        if (id == kExtend) extend(g, *g.shown_restaurant());
        else if (id == kHelp) show_help(g, kHelpWasRead, "fi_bauen.txt", texts()[329], nullptr);
    } else if (note == gui::Note::Answer) {
        if (id == kRestaurantChosen && chosen_restaurant(g, value)) fill_branch_expansion(w);
        else if (id == kDayHasPassed || id == kHourHasPassed) branch_ports().show_extension_price(w);
    }
}

// ---- balance ------------------------------------------------------------------------------------------------------------
void fill_branch_balance(gui::Window& w) {
    enum { kResultName = 1084, kResult = 1126 };
    constexpr int32_t kNoLoans[] = {1157, 1158};
    constexpr gui::Colour kRed = 0x0000ff, kGreen = 0x00a000;
    Game& g = game();
    Ptr<Restaurant>& shown = branch_views().balance_of;
    shown = g.shown_restaurant();
    Restaurant& r = *shown;
    const int32_t year = g.clock().year, day = g.clock().days;
    const auto show = [&w](int32_t id, double amount) { print(w, id, "%.2f $", halves_up(amount)); };
    const auto expense = [&](int32_t kind) { return r.expenses(kind, year, day); };
    const auto income = [&](int32_t kind) { return r.income(kind, year, day); };

    const double all_expenses = expense(kAll);
    show(1137, all_expenses);
    show(1150, expense(int32_t(Expense::Ingredients)));
    const float furnishing = float(expense(14));
    show(1139, expense(0) + furnishing);
    show(1138, expense(int32_t(Expense::Rent)));
    show(1147, expense(int32_t(Expense::Building)));
    show(1146, expense(int32_t(Expense::Furniture)));
    show(1151, r.expense_group(1, day));
    show(1159, r.expense_group(3, day));
    show(8002, expense(int32_t(Expense::Training)));
    const float repairs = float(expense(int32_t(Expense::Repairs)));
    show(1155, expense(int32_t(Expense::Planning)) + repairs);
    show(1154, expense(int32_t(Expense::Purchasing)));
    for (const int32_t id : kNoLoans) w.hide_now(id);

    const double all_income = income(kAll);
    show(1140, all_income);
    float sales = 0;                                        // the groups of guests are the first incomes
    for (int32_t group = 0; group < kGuestGroups; ++group) sales = float(income(group) + sales);
    show(1141, sales);
    show(1142, income(22));
    show(1161, income(int32_t(Income::Other)));
    show(1143, income(int32_t(Income::Furniture)));

    const float in = float(all_income), out = float(all_expenses);
    const gui::Colour colour = in < out ? kRed : kGreen;
    w.set_text_colour(kResultName, colour);
    w.set_text(kResultName, texts()[in < out ? 291 : 292]);
    const double difference = in < out ? double(out) - in : double(in) - out;
    w.set_text_colour(kResult, colour);
    show(kResult, difference);
}
void on_branch_balance_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    Game& g = game();
    if (note == gui::Note::Button && id == kHelp) show_help(g, kHelpWasRead, "fi_bilanz.txt", texts()[278], nullptr);
    if (note != gui::Note::Answer) return;
    if (id == kRestaurantChosen) {
        if (int32_t(value) == -1) return;
        Restaurant* const r = chosen_restaurant(g, value);
        branch_views().balance_of = r;
        if (r) fill_branch_balance(w);
    } else if (id == kMoneyHasChanged || id == kDayHasPassed || id == kHourHasPassed) fill_branch_balance(w);
}

// ---- information ---------------------------------------------------------------------------------------------------------
namespace {
namespace information {
enum { kGuests = 1065, kCurves = 1068, kLastCurve = 1071, kRentName = 1101, kGiveUp = 1103, kMood = 1250, kRent = 1259, kRename = 1260, kChart = 1261 };
constexpr const char* kFont = "VERDANA7.fnt";

void show(gui::Window& w) {
    Game& g = game();
    Restaurant& r = *g.shown_restaurant();
    const auto& views = branch_views().information;
    for (int32_t i = 0; i < 4; ++i) w.press(kCurves + i, views.shows[i] == 1);
    if (!r.bought()) {
        w.show(kRentName, true);
        w.show(kRent, true);
        print(w, kRent, "%d $", r.rent());
        w.set_button_text(kGiveUp, texts()[151]);
    } else {
        w.hide_now(kRentName);
        w.set_button_text(kGiveUp, texts()[1706]);
        print(w, kRent, "%d $", g.played_city().resale_value(*r.building(), r.size()));
    }
    w.set_button_text(kRename, texts()[323]);
    draw_capacity(w, kChart, *views.font, &r, views.shows);
    show_guests(w, kGuests, g.own_player_company(), &r);
    show_moods(w, kMood, texts()[1667], [&](int32_t group) { return r.rating(group, true); });
}
} // namespace information
} // namespace
void fill_branch_information(gui::Window& w) {
    branch_ports().at_end(w, PageEnd::Information);
    gui::MenuSystem& menu = window_ports().menu();
    Ptr<gui::Font>& font = branch_views().information.font;
    if (font) menu.release_font(font.get());
    font = menu.load_font(information::kFont);
    information::show(w);
}
void end_branch_information() {
    Ptr<gui::Font>& font = branch_views().information.font;
    if (font) window_ports().menu().release_font(font.get());
    font = nullptr;
}
void on_branch_information_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    using namespace information;
    Game& g = game();
    Restaurant* const r = g.shown_restaurant().get();
    const auto& views = branch_views().information;
    if (note == gui::Note::Button) {
        if (id == kRename) ask_for_text(g, false, kRestaurantRenamed, texts()[322], texts()[248], r->name(), kNoAnswer, nullptr, 0);
        else if (id >= kCurves && id <= kLastCurve) {
            views.shows[id - kCurves] = int32_t(value);
            draw_capacity(w, kChart, *views.font, r, views.shows);
        } else if (id == kGiveUp) {
            if (r->building()->hours_of_work() == 0 && r->pending_change() == Restaurant::NoChange)
                ask(g, kRestaurantGivenUp, texts()[322], texts()[r->bought() ? 1707 : 325], kNoAnswer, nullptr, -1, false);
        } else if (id == kHelp) show_help(g, kHelpWasRead, "fi_info.txt", texts()[322], nullptr);
    } else if (note == gui::Note::Answer) switch (id) {
    case kRestaurantRenamed:
        r->rename(gui::pointer<const char>(value));
        g.main_window()->notify(kNameHasChanged, gui::Note::Answer, 1);
        break;
    case kRestaurantGivenUp:
        if (r->bought()) branch_ports().earn(own_company(g), kSoldRestaurants, float(g.played_city().resale_value(*r->building(), r->size())));
        r->request_change(Restaurant::Hold);
        break;
    case kRestaurantChosen: if (chosen_restaurant(g, value)) show(w); break;
    case kGuestsHaveChanged:
        if (!r) break;
        show_guests(w, kGuests, g.own_player_company(), r);
        draw_capacity(w, kChart, *views.font, g.shown_restaurant().get(), views.shows);
        break;
    default: break;
    }
}
void save_information_view(Writer& to) { to.write(branch_views().information.shows, 4 * sizeof(int32_t)); }
void load_information_view(Reader& from) { from.read(branch_views().information.shows, 4 * sizeof(int32_t)); }

// ---- manager ------------------------------------------------------------------------------------------------------------
namespace {
namespace manager {
enum { kPlansStaff = 1078, kPlansPrices = 1080, kFreshness = 1082, kQuality, kStress, kService, kMood = 1263, kCourtesyBonus = 1272, kSpeed, kPressureEffect,
       kFurniture = 3000, kPurchase = 8003 };
constexpr int32_t kUtmost = 50;

void show_speed(gui::Window& w, Restaurant& r) { print(w, kSpeed, "%d%%", truncate(r.speed_factor() * 100)); }
void show_pressure(gui::Window& w, Restaurant& r) { print(w, kPressureEffect, "%d", r.pressure_effect()); }
void show_purchase(gui::Window& w, Restaurant& r) { print(w, kPurchase, "%d%%", truncate(r.purchase_factor() * 100)); }
void show_courtesy(gui::Window& w, Restaurant& r) { print(w, kCourtesyBonus, "%+02d", r.courtesy_bonus()); }
void show_staff_moods(gui::Window& w, Restaurant& r) { show_moods(w, kMood, texts()[1668], [&](int32_t group) { return r.staff_rating(group); }); }
void set_plan(Restaurant& r, int32_t plan, bool on) {
    if (on) r.computer_plans() |= plan;
    else r.computer_plans() &= 0xff & ~plan;
}
} // namespace manager
} // namespace
void fill_branch_manager(gui::Window& w) {
    using namespace manager;
    branch_views().managed = game().shown_restaurant();
    Restaurant& r = *branch_views().managed;
    const bool managed = bool(r.manager());
    const auto set = [&w](int32_t id, int32_t first, int32_t last, int32_t value) {
        w.set_range(id, first, last, false);
        w.set_value(id, value);
    };
    set(kFreshness, 0, 100, managed ? r.least_freshness() : -1);
    set(kFurniture, 0, 100, managed ? r.least_condition() : -1);
    set(kQuality, -kUtmost, kUtmost, managed ? r.courtesy() : 0);
    w.follow_slider(kQuality, true);
    set(kStress, 0, kUtmost, r.staff_pressure());
    w.follow_slider(kStress, true);
    set(kService, -kUtmost, kUtmost, managed ? r.haggling() : 0);
    w.follow_slider(kService, true);
    show_speed(w, r);
    show_pressure(w, r);
    show_purchase(w, r);
    show_courtesy(w, r);
    const int32_t plans = r.computer_plans();
    w.press(kPlansStaff, plans & Restaurant::kPlansStaff);
    w.press(kPlansPrices, plans & Restaurant::kPlansPrices);
    show_staff_moods(w, r);
}
void on_branch_manager_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    using namespace manager;
    Game& g = game();
    Restaurant* const r = branch_views().managed.get();
    switch (note) {
    case gui::Note::Button:
        if (id == kPlansStaff) set_plan(*r, Restaurant::kPlansStaff, value == 1);
        else if (id == kPlansPrices) set_plan(*r, Restaurant::kPlansPrices, value == 1);
        else if (id == kHelp) show_help(g, kHelpWasRead, "fi_manager.txt", texts()[330], nullptr);
        break;
    case gui::Note::Slider:                                 // was let go
        if (id == kFreshness) r->least_freshness() = int32_t(value);
        else if (id == kFurniture) r->least_condition() = int32_t(value);
        else if (id == kQuality || id == kStress || id == kService) {
            r->rate_staff();
            show_staff_moods(w, *r);
        }
        break;
    case gui::Note::SliderChanged:
        if (id == kQuality || id == kStress) {
            (id == kQuality ? r->courtesy() : r->staff_pressure()) = int32_t(value);
            r->update_speeds();
            show_speed(w, *r);
            if (id == kQuality) show_courtesy(w, *r);
            else show_pressure(w, *r);
        } else if (id == kService) {
            r->haggling() = int32_t(value);
            show_purchase(w, *r);
            show_courtesy(w, *r);
        }
        break;
    case gui::Note::Answer: if (id == kRestaurantChosen && chosen_restaurant(g, value)) fill_branch_manager(w); break;
    default: break;
    }
}
} // namespace pc2::sim
