// Whether what a window is about still exists.
#include "sim/page_subjects.h"
#include <algorithm>
#include <iterator>
#include "sim/ad_campaign.h"
#include "sim/branch_views.h"
#include "sim/building.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/furniture.h"
#include "sim/game.h"
#include "sim/object_windows.h"
#include "sim/person.h"
#include "sim/restaurant.h"
#include "sim/view_town_ports.h"
#include "sim/warehouse.h"
#include "sim/window_events.h"

namespace pc2::sim {
namespace {
Company& user() { return *game().company(game().own_company()); }
bool has(const List& l, const void* what) { return what && l.position_of(address_of(what)) >= 0; }
bool is_warehouse(const Warehouse* w) {
    for (int32_t i = 0; i < kCompanies; ++i) if (Company* const c = game().company_or_none(i); c && has(c->warehouses(), w)) return true;
    return false;
}
bool is_house_with_restaurant(Building* b) {
    Company* const c = b ? game().company_or_none(b->company()) : nullptr;
    return c && c->restaurants().at<Restaurant>(b->premises());
}
bool has_shift(Restaurant& r, int32_t position) { return position == -1 || r.staff().at<Shift>(position); } // -1: the page shows that nobody works there

// Whether the page can still do what this element is for. It may have remembered things since it was filled.
bool can_do(Window kind, int32_t id) {
    BranchViews& own = branch_views();
    const ObjectWindows& others = object_windows();
    const Ptr<Restaurant>& shown = game().shown_restaurant();
    switch (kind) {
    case Window::BranchFurnishing: return shown && has(user().restaurants(), own.furnishing.restaurant.get());
    case Window::BranchDecorator: return shown && has(user().restaurants(), own.decorator.restaurant.get());
    case Window::BranchManager: return shown && has(user().restaurants(), own.managed.get());
    case Window::BranchAdvertising: return shown && has(user().campaigns(), own.advertising.campaign.get());
    case Window::BranchStaff:
    case Window::SelectedEmployee: {
        constexpr int32_t kHire = 9011;
        Restaurant* const r = shown && own.staff.company ? own.staff.company->restaurants().at<Restaurant>(own.staff.restaurant) : nullptr;
        return r && (id == kHire || has_shift(*r, own.staff.marked));
    }
    case Window::RivalStaff: {
        constexpr int32_t kRecruit = 1292, kBeat = 1296;    // the buttons that ask first
        return shown && is_open(others.staff_restaurant.get()) && ((id >= kRecruit && id <= kBeat)
            || has_shift(*others.staff_restaurant, others.staff_position));
    }
    case Window::RivalMenu: return true;
    case Window::RivalAnnoyances: {
        constexpr int32_t kLabourOfficial = 8001, kHygieneOfficial = 8002, kTradeOfficial = 8024, kPolice = 8025;
        if (id == kPolice) return true;
        return shown && (user().headquarters() || id == kLabourOfficial || id == kHygieneOfficial || id == kTradeOfficial);
    }
    case Window::SelectedOven: return shown && has(shown->furniture(), others.oven.get());
    case Window::SelectedBranch: return is_open(others.branch.get());
    case Window::SelectedPublicBuilding: return true;
    case Window::WarehouseInformation: return has(user().warehouses(), others.warehouse.get());
    case Window::WarehouseDeliveries: return has(user().warehouses(), others.deliveries.get());
    case Window::SelectedRivalWarehouse: return is_warehouse(others.rival_warehouse.get());
    default: return has_subject(kind);
    }
}
} // namespace

namespace {
struct Subject { const void* what = nullptr; int32_t state = 0; bool operator==(const Subject&) const = default; };
// only the thread of the windows asks
struct Question { Window page{}; int32_t yes = 0; Subject about; bool is_open = false, is_answered = false; } g_question;

int32_t* chosen_line(Window page) {                         // of a list of shifts
    switch (page) {
    case Window::BranchStaff:
    case Window::SelectedEmployee: return &branch_views().staff.marked;
    case Window::StatisticsStaff: return &town_view_state().staff.employee;
    case Window::RivalStaff: return &object_windows().staff_position;
    default: return nullptr;
    }
}
Restaurant* listed_restaurant(Window page) {
    const auto of = [](Company* c, int32_t id) { return c ? c->restaurants().at<Restaurant>(id) : nullptr; };
    if (page == Window::StatisticsStaff) return of(town_view_state().staff.company.get(), town_view_state().staff.restaurant);
    if (page == Window::RivalStaff) return is_open(object_windows().staff_restaurant.get()) ? object_windows().staff_restaurant.get() : nullptr;
    return of(branch_views().staff.company.get(), branch_views().staff.restaurant);
}
const Employee* employee_in(Window page, int32_t line) {
    Restaurant* const r = listed_restaurant(page);
    Shift* const s = r ? r->staff().at<Shift>(line) : nullptr;
    return s ? s->employee.get() : nullptr;
}
bool is_about_employee(int32_t yes) {
    constexpr int32_t kAll[] = {kDismissEmployee, kSkillCourse, kSpeedCourse, kTreatment, kEntice, kBribeSkill, kBribeSpeed, kBribeMotivation, kBeatUp};
    return std::ranges::find(kAll, yes) != std::end(kAll);
}
// What "yes" would be for now. Nothing: another question, which is not about something that can go away without the user.
Subject subject_of(Window page, int32_t yes) {
    Game& g = game();
    if (is_about_employee(yes)) {
        if (const int32_t* const line = chosen_line(page)) return {employee_in(page, *line)};
        if (Person* const p = page == Window::SelectedRivalEmployee ? g.shown_person().get() : nullptr)
            if (Employee* const e = g.staff().at<Employee>(p->employee())) return {e, e->company()};
    }
    if ((page == Window::BranchInformation && yes == kRestaurantGivenUp) || (page == Window::SelectedFurniture && yes == kSellEverything))
        return {g.shown_restaurant().get()};
    if (page == Window::ConstructBuilding && yes == kBuild && g.shown_building()) return {g.shown_building().get(), g.shown_building()->company()};
    return {};
}
// True: the answer is for the right one, or can be led to him.
bool is_meant(Window page, int32_t yes) {
    if (!g_question.is_answered || g_question.yes != yes) return true;      // not from a question
    const Subject about = g_question.about;
    g_question = {};
    if (!about.what || subject_of(page, yes) == about) return true;
    int32_t* const line = chosen_line(page);
    Restaurant* const r = line ? listed_restaurant(page) : nullptr;
    for (int32_t i = 0; r && i < r->staff().count; ++i) if (employee_in(page, i) == about.what) {
        *line = i;
        return true;
    }
    return false;
}
} // namespace
void question_was_asked(Window page, int32_t yes) { g_question = {page, yes, subject_of(page, yes), true, false}; }
void question_was_answered() { g_question.is_answered = g_question.is_open; }
void question_was_closed() { if (!g_question.is_answered) g_question = {}; }
void question_follows_user() { if (g_question.is_open) g_question.about = subject_of(g_question.page, g_question.yes); }

bool is_open(const Restaurant* r) {
    for (int32_t i = 0; i < kCompanies; ++i) if (Company* const c = game().company_or_none(i); c && has(c->restaurants(), r)) return true;
    return false;
}
bool has_subject(Window kind) {
    Game& g = game();
    switch (kind) {
    case Window::BranchInformation:
    case Window::BranchStaff:
    case Window::BranchFurnishing:
    case Window::BranchMenu:
    case Window::BranchBalance:
    case Window::BranchAdvertising:
    case Window::BranchDecorator:
    case Window::BranchManager:
    case Window::BranchExpansion:
    case Window::SelectedFurniture:
    case Window::SelectedOven:
    case Window::WarehouseStock:
    case Window::Pests:
    case Window::RivalInformation:
    case Window::RivalStaff:
    case Window::RivalFurnishing:
    case Window::RivalMenu:
    case Window::RivalContest:
    case Window::RivalManager: return bool(g.shown_restaurant());
    case Window::RivalAnnoyances:                           // these two also show who waits in the user's headquarters
    case Window::RivalAttacks: return g.shown_restaurant() && user().headquarters();
    case Window::HireCriminals:
    case Window::Syndicate:
    case Window::HeadquartersGuards:
    case Window::HeadquartersExpansion:
    case Window::HeadquartersInformation: return bool(user().headquarters());
    case Window::WarehouseInformation:
    case Window::WarehouseDeliveries:
    case Window::WarehouseExpansion: return g.shown_building() && user().warehouse_in(g.shown_building().get());
    case Window::SelectedRivalWarehouse: {
        Company* const owner = g.shown_building() ? g.company_or_none(g.shown_building()->company()) : nullptr;
        return owner && owner->warehouse_in(g.shown_building().get());
    }
    case Window::SelectedBranch:
    case Window::SelectedRivalBranch: return is_house_with_restaurant(g.shown_building().get());
    case Window::SelectedPublicBuilding: return bool(g.shown_building());
    default: return true;
    }
}
bool is_too_late(Window kind, int32_t id, gui::Note note) {
    constexpr int32_t kHelp = 8000, kHelpOfBranch = 8035;   // about the page as such
    switch (note) {
    case gui::Note::Button:
        if (id == kHelp || (id == kHelpOfBranch && kind == Window::SelectedBranch)) return false;
        break;
    case gui::Note::WindowShow:
    case gui::Note::WindowHide:
    case gui::Note::WindowUpdate:
    case gui::Note::Shutdown:
    case gui::Note::Timer: return false;
    case gui::Note::Answer:                                 // these tell the page what else it is about, or that it has to close
        if (id == kOtherRestaurant || id == kOtherRival || id == kWarehouseIsGone || id == kObjectIsGone) return false;
        // Nor the news that make the page look again who works there; it does this also when the one that it showed has left.
        if (id == kStaffHasChanged && (kind == Window::BranchStaff || kind == Window::SelectedEmployee || kind == Window::RivalStaff)) return false;
        if (id == kHourHasPassed && (kind == Window::BranchStaff || kind == Window::SelectedEmployee)) return false;
        break;
    default: break;
    }
    return !can_do(kind, id) || (note == gui::Note::Answer && !is_meant(kind, id));
}
} // namespace pc2::sim
