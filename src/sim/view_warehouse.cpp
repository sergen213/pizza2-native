// Pages about warehouses, their stock and their suppliers.
#include <algorithm>
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/game.h"
#include "sim/game_queries.h"
#include "sim/host.h"
#include "sim/new_list.h"
#include "sim/object_windows.h"
#include "sim/original_sort.h"
#include "sim/person.h"
#include "sim/restaurant.h"
#include "sim/rounding.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"
#include "sim/visits.h"
#include "sim/warehouse.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
constexpr int32_t kHelp = 8000;
constexpr int32_t kNothing = 16, kDeliveriesTitle = 419, kTerminate = 151, kSell = 1706, kEnoughTerminate = 429, kEnoughSell = 1708; // phrases
constexpr int32_t kLevels = 3;
constexpr int32_t kRoom[kLevels] = {33, 66, 100}, kSmallRoom[kLevels] = {30, 60, 95}; // of the pictures, percent

int32_t percent_fresh(const Supplier& s) { return s.freshness / 10; }
// Compared with the dearest one, for this company.
void show_supplier_of(gui::Window& w, Company& c, Supplier* s, int32_t name_id, int32_t freshness_id, int32_t price_id) {
    constexpr int32_t kNoSupplier = 150;
    City& city = played_city();
    float dearest = 0;
    for (int32_t i = 0; i < City::kSuppliers; ++i) if (const double price = c.ingredient_price(city, city.supplier(i)); price > dearest) dearest = float(price);
    const float price = float(c.ingredient_price(city, s) * 100);
    w.set_text(name_id, s ? s->name : texts()[kNoSupplier]);
    w.set_value(freshness_id, s ? percent_fresh(*s) : 0);
    w.set_value(price_id, s ? truncate(double(price) / dearest) : 0);
}
void visit_supplier(Supplier* s, int32_t answer = kVisitSupplier) {
    if (s) game().main_window()->notify(answer, gui::Note::Answer, address_of(played_city().building_at(s->place)));
}
void choose_from_warehouses(int32_t answer, int32_t title, int32_t text) {
    const List& all = own_company().warehouses();
    List* const lines = new_list();
    for (int32_t i = 0; i < all.count; ++i) add_line(*lines, all.at<Warehouse>(i)->name(), uint32_t(i));
    choose_from_list(game(), answer, texts()[title], texts()[text], lines, 0, nullptr);
}
// The arrows of a page: the next one in the company's list, or nullptr.
Warehouse* step_through_warehouses(int32_t& position, int32_t step) {
    const List& all = own_company().warehouses();
    position += step;
    if (position < 0) position = all.count - 1;
    else if (position >= all.count) position = 0;
    return all.at<Warehouse>(position);
}
void ask_to_give_up(bool sells) {
    ask(game(), kGiveUpWarehouse, texts()[kDeliveriesTitle], texts()[sells ? kEnoughSell : kEnoughTerminate], kNoAnswer, nullptr, -1, false);
}
// The page goes on with the one before, or closes with the last one.
bool give_up(Ptr<Warehouse>& shown, int32_t& position) {
    Company& own = own_company();
    if (shown->is_built()) own.earn(Income::FormerRestaurants, float(played_city().resale_value(*shown->building(), shown->level())), -1, false);
    game().remove_warehouse(*shown);
    if (own.warehouses().count <= 0) {
        game().shown_building() = nullptr;
        leave_page();
        return false;
    }
    position = std::max(position - 1, 0);
    shown = own.warehouses().at<Warehouse>(position);
    game().shown_building() = shown->building();
    return true;
}
} // namespace

// ---- a warehouse of a competitor ----------------------------------------------------------------------------------------------------------
static void show_rival_warehouse_now(gui::Window& w) {
    enum { kFreshness = 1089, kPrice, kFill, kSize, kCustomers = 1293, kSupplier };
    enum { kSendBomb = 8004, kCouriers = 8011, kCouriersInside = 8021, kCouriersComing = 8027 };
    constexpr int32_t kOfBomb[] = {8029, 8030, 8012, kCouriers, kSendBomb, 8020, 8024, 8025, kCouriersComing, kCouriersInside, 8031}; // with their labels
    constexpr int32_t kLevelForBomb = 6;
    Game& g = game();
    Warehouse& house = *object_windows().rival_warehouse;
    w.set_value(kFill, house.fill_percent());
    w.set_value(kSize, kSmallRoom[house.level()]);
    show_number(w, kCustomers, house.count_customers());
    show_supplier_of(w, *g.company_or_none(house.company()), played_city().supplier(house.supplier()), kSupplier, kFreshness, kPrice);
    Company& own = own_company();
    const bool may_bomb = own.level() >= kLevelForBomb;
    for (const int32_t id : kOfBomb) w.show(id, may_bomb);
    if (!may_bomb) return;
    show_helpers(w, kCouriers, own, Role::Courier);
    Building* const b = g.shown_building().get();
    show_number(w, kCouriersInside, count_at_work(g, Job::BlowUpWarehouse, Role::Courier, b, g.own_player_company()));
    show_number(w, kCouriersComing, count_on_the_way(g, Job::BlowUpWarehouse, Role::Courier, b, g.own_player_company()));
}
void show_rival_warehouse(gui::Window& w) {
    enum { kName = 1281, kLogo = 8013, kPriceOfBomb = 8030 };
    Building& b = *game().shown_building();
    Company& c = *game().company_or_none(b.company());
    w.set_text(kName, c.name());
    show_logo(w, kLogo, &c);
    object_windows().rival_warehouse = c.warehouse_in(&b);
    show_money(w, kPriceOfBomb, kBombPrice.of(kBomb));
    show_rival_warehouse_now(w);
}
void on_rival_warehouse_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    enum { kVisitItsSupplier = 1295, kSendBomb = 8004 };
    constexpr int32_t kNoFreeCourier = 39;
    Game& g = game();
    if (note == gui::Note::Answer) {
        if (id == kPeopleHaveMoved && g.shown_building()) show_rival_warehouse_now(w);
        else if (id == kWarehouseIsGone) leave_page();
        return;
    }
    if (note != gui::Note::Button) return;
    Warehouse& house = *object_windows().rival_warehouse;
    switch (id) {
    case kHelp: help("In_fremdes Lager.txt", text_id::kWarehouseOfCompetitor); break;
    case kVisitItsSupplier: visit_supplier(played_city().supplier(house.supplier())); break;
    case kSendBomb: {
        if (!is_attackable(g.shown_building().get())) return;
        Company& own = own_company();
        Henchman* const h = own.find_idle(Role::Courier);
        if (!h) return warn(kNoFreeCourier);
        Person* const courier = g.person(h->person);
        if (!courier || !pay_for_crime(own, kBombPrice.of(kBomb))) return;
        kBombPrice.use_up();
        user_missions().note(Mission::AttackWarehouse);
        send_bomber(*courier, *house.building(), Job::BlowUpWarehouse);
        show_rival_warehouse_now(w);
        break;
    }
    default: break;
    }
}

// ---- the store room of a restaurant -------------------------------------------------------------------------------------------------------
static void show_stock_now(gui::Window& w) {
    enum { kFill = 1091, kFreshness, kSize = 1297, kWarehouseLabel, kWarehouse = 1305, kHelpers = 1313, kFetchers, kLoad, kStocked };
    enum { kVisitIt = 8002, kSupplier = 8033, kVisitItsSupplier, kSupplierLabel = 8041, kSupplierFreshness, kFillLabel, kWarehouseFill, kFaces = 8316 };
    Restaurant& restaurant = *game().shown_restaurant();
    w.set_value(kSize, kRoom[restaurant.size()]);
    w.set_value(kFill, kSmallRoom[restaurant.size()]);
    w.set_value(kFreshness, restaurant.mean_freshness());
    Warehouse* const house = own_company().warehouse_for(&restaurant);
    Supplier* supplier = nullptr;
    const char* const nothing = texts()[kNothing];
    if (!house) {
        show_visible(w, {kWarehouseLabel, kVisitItsSupplier, kSupplierLabel, kVisitIt, kFillLabel}, false);
        for (const int32_t id : {int32_t(kWarehouse), int32_t(kWarehouseFill), int32_t(kSupplierFreshness), int32_t(kSupplier)}) w.set_text(id, nothing);
    } else {
        w.set_text(kWarehouse, house->name());
        show_visible(w, {kVisitIt, kWarehouseLabel, kFillLabel}, true);
        show_percent(w, kWarehouseFill, house->fill_percent());
        if (house->supplier() == Warehouse::kNone) {
            w.hide_now(kVisitItsSupplier);
            w.set_text(kSupplierFreshness, nothing);
            w.set_text(kSupplier, nothing);
            w.hide_now(kSupplierLabel);
        } else {
            supplier = played_city().supplier(house->supplier());
            w.set_text(kSupplier, supplier->name);
            show_visible(w, {kVisitItsSupplier, kSupplierLabel}, true);
            show_percent(w, kSupplierFreshness, percent_fresh(*supplier));
        }
    }
    int32_t helpers = 0, fetchers = 0;
    for (int32_t i = 0; i < restaurant.count_staff(kAll); ++i) {
        Employee& e = *restaurant.staff().at<Shift>(i)->employee;
        if (e.profession() != Profession::ErrandBoy || e.person()->off_duty()) continue;
        ++helpers;
        fetchers += e.duty() == Duty::FetchStock;
    }
    show_number(w, kHelpers, helpers);
    show_number(w, kFetchers, fetchers);
    show_percent(w, kLoad, restaurant.job_load(int(Profession::ErrandBoy)));
    show_percent(w, kStocked, restaurant.stock_level());
    show_satisfaction(w, kFaces, supplier, supplier ? percent_fresh(*supplier) : 0);
}
void show_stock(gui::Window& w) {
    enum { kSlider = 8015, kText = 8017 };
    w.follow_slider(kSlider, true);
    w.set_value(kSlider, object_windows().least_freshness);
    attach_text(w, kSlider, kText, "%d %%");
    show_stock_now(w);
}
void on_stock_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    enum { kVisitIt = 8002, kSlider = 8015, kThrowAway = 8018, kVisitItsSupplier = 8034 };
    int32_t& least_freshness = object_windows().least_freshness;
    if (note == gui::Note::Slider) {
        if (id == kSlider) least_freshness = int32_t(value);
    } else if (note == gui::Note::Answer) {
        if (id == kStockHasChanged || id == kStockWasDelivered) show_stock_now(w);
    } else if (note == gui::Note::Button) {
        Restaurant* const r = game().shown_restaurant().get();
        switch (id) {
        case kHelp: help("In_kisten.txt", text_id::kStockOfRestaurant); break;
        case kVisitIt:
            if (Warehouse* const house = own_company().warehouse_for(r))
                game().main_window()->notify(kShowWarehouse, gui::Note::Answer, address_of(house->building().get()));
            break;
        case kThrowAway: r->throw_away_stale(least_freshness); break;
        case kVisitItsSupplier:
            if (Warehouse* const house = own_company().warehouse_for(r); house && house->supplier() != Warehouse::kNone)
                visit_supplier(played_city().supplier(house->supplier()), kShowSupplier);
            break;
        default: break;
        }
    }
}

// ---- a warehouse of the user ---------------------------------------------------------------------------------------------------------------
namespace {
    enum { kWarehouseBefore = 1339, kChooseAnother, kWarehouseAfter, kRentText = 1343, kRent, kGiveUp, kChooseItsSupplier = 1356, kVisitChosen = 1363 };
}
static void show_warehouse_now(gui::Window& w) {
    enum { kSize = 1348, kSmallSize, kFreshness = 1352, kFill, kSupplierFreshness = 1358, kSupplierPrice, kSupplier = 8001, kFaces = 9135 };
    ObjectWindows& state = object_windows();
    Warehouse& house = *state.warehouse;
    state.chosen_supplier = house.supplier();
    City& city = played_city();
    Supplier* const supplier = city.supplier(state.chosen_supplier);
    show_supplier_of(w, own_company(), supplier, kSupplier, kSupplierFreshness, kSupplierPrice);
    const int32_t freshness = house.freshness();
    w.set_value(kSize, kRoom[house.level()]);
    w.set_value(kSmallSize, kSmallRoom[house.level()]);
    w.set_value(kFreshness, freshness);
    w.set_value(kFill, house.fill_percent());
    w.set_button_text(kChooseAnother, house.name());
    show_visible(w, {kRentText}, !house.is_built());
    show_money(w, kRent, house.is_built() ? city.resale_value(*house.building(), house.level()) : house.rent());
    show_satisfaction(w, kFaces, supplier, freshness);
}
void show_warehouse(gui::Window& w) {
    ObjectWindows& state = object_windows();
    state.warehouse = own_company().warehouse_in(game().shown_building().get());
    state.warehouse_position = own_company().position_of_warehouse(state.warehouse.get());
    set_text_of_button(w, kGiveUp, state.warehouse->is_built() ? kSell : kTerminate);
    show_warehouse_now(w);
}
void on_warehouse_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    Game& g = game();
    ObjectWindows& state = object_windows();
    if (note == gui::Note::Answer) {
        switch (id) {
        case kChooseWarehouseSupplier:
            state.warehouse->choose_supplier(g.dialog_value());
            show_warehouse_now(w);
            break;
        case kChooseWarehouse:
            if (Warehouse* const chosen = own_company().warehouses().at<Warehouse>(g.dialog_value())) {
                state.warehouse = chosen;
                chosen->building()->show();
                g.shown_building() = chosen->building();
                show_warehouse_now(w);
            }
            break;
        case kPeopleHaveMoved: show_warehouse_now(w); break;
        case kGiveUpWarehouse: if (give_up(state.warehouse, state.warehouse_position)) show_warehouse_now(w); break;
        case kWarehouseIsGone: leave_page(); break;
        default: break;
        }
        return;
    }
    if (note != gui::Note::Button) return;
    switch (id) {
    case kHelp: help("In_lagerinfo.txt", text_id::kWarehouse); break;
    case kWarehouseBefore:
    case kWarehouseAfter:
        if (Warehouse* const next = step_through_warehouses(state.warehouse_position, id == kWarehouseBefore ? -1 : 1)) {
            state.warehouse = next;
            g.shown_building() = next->building();
            show_warehouse_now(w);
            next->building()->show();
        }
        break;
    case kChooseAnother: choose_from_warehouses(kChooseWarehouse, text_id::kChoiceOfWarehouses, text_id::kChooseWarehouse); break;
    case kGiveUp: ask_to_give_up(state.warehouse->is_built()); break;
    case kChooseItsSupplier: {
        constexpr int32_t kNoSupplier = 150;
        List* const lines = new_list();
        add_line(*lines, texts()[kNoSupplier], uint32_t(Warehouse::kNone));
        for (int32_t i = 0; i < City::kSuppliers; ++i) add_line(*lines, played_city().supplier(i)->name, uint32_t(i));
        choose_from_list(g, kChooseWarehouseSupplier, texts()[text_id::kChoiceOfSuppliers], texts()[text_id::kChooseSupplier], lines, 0, nullptr);
        break;
    }
    case kVisitChosen: visit_supplier(played_city().supplier(state.chosen_supplier)); break;
    default: break;
    }
}

// ---- larger --------------------------------------------------------------------------------------------------------------------------------------
namespace {
constexpr SpecialPrice kExtensionPrice{Reward::CheapExtension, false, Reward::None, Punishment::None};
int32_t extension_price(City& city, Warehouse& house) {
    const int32_t price = city.extension_cost(Work::Warehouse, house.level());
    return user_missions().rewards()[int(Reward::CheapExtension)] ? price / 2 : kExtensionPrice.of(price); // not for nothing, as others
}
} // namespace
void show_warehouse_expansion(gui::Window& w) {
    enum { kFaces = 1250, kTime = 1259, kPrice = 1262 };
    constexpr int32_t kHours = 3, kHourText = 55;
    Building& b = *game().shown_building();
    City& city = *game().city(b.city());
    Warehouse& house = *own_company().warehouses().at<Warehouse>(b.premises());
    Supplier* const supplier = city.supplier(house.supplier());
    show_money(w, kPrice, extension_price(city, house));
    if (house.level() == 0 || house.level() == 1) print(w, kTime, "%d %s", kHours, texts()[kHourText]);
    show_satisfaction(w, kFaces, supplier, house.freshness());
}
void on_warehouse_expansion_event(gui::Window&, int32_t id, gui::Note note, uint32_t) {
    constexpr int32_t kBegin = 1103, kNoMoney = 32;
    if (note == gui::Note::Answer) {
        if (id == kWarehouseIsGone) leave_page();
        return;
    }
    if (note != gui::Note::Button) return;
    if (id == kHelp) help("In_lager ausbauen.txt", text_id::kExpandWarehouse);
    else if (id == kBegin) {
        Game& g = game();
        Company& own = own_company();
        Building& b = *g.shown_building();
        const int32_t price = extension_price(*g.city(b.city()), *own.warehouses().at<Warehouse>(b.premises()));
        if (!own.pay(Expense::Building, float(price), true, -1)) return warn(kNoMoney);
        kExtensionPrice.use_up();
        b.price() = price;
        played_city().start_work(b, Work::Warehouse, g.own_player_company(), BuildingType::Any, -1);
        user_missions().note(Mission::ExtendWarehouse);
        g.main_window()->notify(kExpansionBegins, gui::Note::Answer);
    }
}

// ---- which restaurants a warehouse supplies ----------------------------------------------------------------------------------------------
namespace {
constexpr int32_t kRows = 8, kPixels = 100;                 // the scroll bar counts in hundredths of a line
enum { kCustomerScrollBar = 1077, kCustomerButtons = 1078, kCustomerNames = 1200, kCustomerShares = 1300 };
enum { kDeliveriesBefore = 8172, kChooseDeliveriesOf, kDeliveriesAfter, kRentLabel, kRentOrValue, kGiveUpDeliveries, kOrders = 8196 };
Restaurant& own_restaurant(int32_t position) { return *own_company().restaurants().at<Restaurant>(position); }

void sort_customers(int32_t count) {
    ObjectWindows& state = object_windows();
    end_deliveries();
    if (count <= 0) return;
    state.customers = static_cast<int32_t*>(host().allocate(uint32_t(count) * sizeof(int32_t)));
    const std::span positions(state.customers.get(), size_t(count));
    for (int32_t i = 0; i < count; ++i) positions[size_t(i)] = i;
    if (state.customer_order == 0) original_sort(positions, [](int32_t a, int32_t b) {
        return compare_names(own_restaurant(a).name(), own_restaurant(b).name());
    });
    else original_sort(positions, [&](int32_t a, int32_t b) {
        const int32_t x = state.deliveries->share_of(own_restaurant(a).number()), y = state.deliveries->share_of(own_restaurant(b).number());
        return x == y ? 0 : x < y ? 1 : -1;
    });
}
void show_customers(gui::Window& w, int32_t first) {
    const ObjectWindows& state = object_windows();
    const int32_t count = own_company().restaurants().count;
    if (count <= kRows) first = 0;
    for (int32_t row = 0; row < std::min(count, kRows); ++row) {
        Restaurant& r = own_restaurant(state.customers[first + row]);
        w.set_text(kCustomerNames + row, r.name());
        const bool is_customer = state.deliveries->supplies(r.number());
        w.set_text_colour(kCustomerNames + row, is_customer ? kBlack : kRed);
        w.press(kCustomerButtons + row, is_customer);
        show_percent(w, kCustomerShares + row, is_customer ? state.deliveries->share_of(r.number()) : 0);
    }
}
void show_deliveries_now(gui::Window& w) {
    constexpr int32_t kFaces = 8136;
    ObjectWindows& state = object_windows();
    Warehouse& house = *state.deliveries;
    w.set_button_text(kChooseDeliveriesOf, house.name());
    const int32_t count = own_company().restaurants().count;
    sort_customers(count);
    for (int32_t row = 0; row < kRows; ++row) show_visible(w, {kCustomerButtons + row, kCustomerNames + row, kCustomerShares + row}, true);
    w.show(kCustomerScrollBar, true);
    for (int32_t row = kRows - 1; row >= count; --row) show_visible(w, {kCustomerShares + row, kCustomerNames + row, kCustomerButtons + row}, false);
    if (count <= kRows) w.hide_now(kCustomerScrollBar);
    else {
        state.first_customer = 0;
        w.set_range(kCustomerScrollBar, 0, (count - kRows) * kPixels, false);
        w.set_value(kCustomerScrollBar, state.first_customer * kPixels);
        w.follow_slider(kCustomerScrollBar, true);
    }
    if (count) show_customers(w, state.first_customer);
    show_visible(w, {kRentLabel, kRentOrValue}, !house.is_built());
    if (!house.is_built()) show_money(w, kRentOrValue, house.rent());
    City& city = *game().city(house.building()->city());
    show_satisfaction(w, kFaces, city.supplier(house.supplier()), house.freshness());
    show_money(w, kRentOrValue, house.is_built() ? city.resale_value(*house.building(), house.level()) : house.rent());
}
} // namespace
void end_deliveries() {
    Ptr<int32_t>& customers = object_windows().customers;
    if (!customers) return;
    host().release(customers.get());
    customers = nullptr;
}
void show_deliveries(gui::Window& w) {
    ObjectWindows& state = object_windows();
    w.end_function = object_window_ports().function(ObjectWindowPorts::End::Deliveries);
    w.end_argument = 0;
    state.deliveries = own_company().warehouse_in(game().shown_building().get());
    state.deliveries_position = own_company().position_of_warehouse(state.deliveries.get());
    w.add_group(gui::Group::Kind::OneDown, {{kOrders, kOrders + 1}});
    w.press(kOrders + state.customer_order, true);
    show_deliveries_now(w);
    set_text_of_button(w, kGiveUpDeliveries, state.deliveries->is_built() ? kSell : kTerminate);
}
void on_deliveries_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    Game& g = game();
    Company& own = own_company();
    ObjectWindows& state = object_windows();
    const auto change_to = [&](Warehouse& house) {
        state.deliveries = &house;
        g.shown_building() = house.building();
    };
    switch (note) {
    case gui::Note::Slider: if (id == kCustomerScrollBar) state.first_customer = int32_t(value) / kPixels; break;
    case gui::Note::SliderChanged: if (id == kCustomerScrollBar) show_customers(w, int32_t(value) / kPixels); break;
    case gui::Note::Answer:
        switch (id) {
        case kHourHasPassed: show_deliveries_now(w); break;
        case kGiveUpWarehouse: if (give_up(state.deliveries, state.deliveries_position)) show_deliveries_now(w); break;
        case kChooseDeliveries:
            if (Warehouse* const chosen = own.warehouses().at<Warehouse>(g.dialog_value())) {
                change_to(*chosen);
                chosen->building()->show();
                show_deliveries_now(w);
            }
            break;
        case kWarehouseIsGone: leave_page(); break;
        default: break;
        }
        break;
    case gui::Note::Button:
        if (id >= kCustomerButtons && id < kCustomerButtons + kRows) {
            Restaurant* const r = own.restaurants().at<Restaurant>(state.customers[state.first_customer + id - kCustomerButtons]);
            if (!r) return;
            if (value) own.supply_from(r, state.deliveries.get());
            else state.deliveries->remove_customer(*r);
            return show_deliveries_now(w);
        }
        switch (id) {
        case kHelp: help("In_transporter.txt", kDeliveriesTitle); break;
        case kChooseDeliveriesOf: choose_from_warehouses(kChooseDeliveries, kDeliveriesTitle, text_id::kChooseWarehouseOfDeliveries); break;
        case kDeliveriesBefore:
        case kDeliveriesAfter:
            if (Warehouse* const next = step_through_warehouses(state.deliveries_position, id == kDeliveriesBefore ? -1 : 1)) {
                change_to(*next);
                show_deliveries_now(w);
                next->building()->show();
            }
            break;
        case kGiveUpDeliveries: ask_to_give_up(false); break; // the question is the same when it is sold
        case kOrders:
        case kOrders + 1:
            state.customer_order = id - kOrders;
            show_deliveries_now(w);
            break;
        default: break;
        }
        break;
    default: break;
    }
}

// ---- a supplier -----------------------------------------------------------------------------------------------------------------------------------
static void show_supplier_customers(gui::Window& w) {
    constexpr int32_t kNames[kCompanies] = {1361, 1363, 1367, 1369, 1371, 1373}; // the next id: the share
    const int32_t number = object_windows().supplier;
    const int32_t* const delivered = played_city().supplier(number)->delivered_yesterday;
    int32_t all = 0;
    for (int32_t i = 0; i < kCompanies; ++i) all += delivered[i];
    for (const int32_t id : kNames) for (const int32_t text : {id, id + 1}) w.set_text(text, texts()[kNothing]);
    const int32_t* id = kNames;
    for (int32_t i = 0; i < kCompanies; ++i) {
        Company* const c = game().company_or_none(i);
        if (!c || !uses_supplier(number, c->number())) continue;
        w.set_text_colour(*id, c->colour());
        w.set_text(*id, c->name());
        show_percent(w, *id + 1, all < 1 ? 0 : delivered[i] * 100 / all);
        ++id;
    }
}
namespace { enum { kSupplierBefore = 9138, kSupplierName, kSupplierAfter }; }
void load_chosen_supplier(Reader& in) { in.get(object_windows().chosen_supplier); }
void save_chosen_supplier(Writer& out) { out.put(object_windows().chosen_supplier); }
static void show_supplier_now(gui::Window& w) {
    enum { kFreshness = 1353, kQuality = 1355, kDiscount = 1357, kPrice = 1359, kFaces = 9135 };
    City& city = played_city();
    Supplier& s = *city.supplier(object_windows().supplier);
    w.set_button_text(kSupplierName, s.name);
    w.set_value(kFreshness, percent_fresh(s));
    w.set_value(kQuality, s.quality);
    constexpr int32_t kPercentPerRise = 500;                // the bar is empty at a fifth more for each warehouse
    w.set_value(kDiscount, truncate(100 - double(s.rise_per_warehouse) * kPercentPerRise));
    w.set_value(kPrice, truncate(double(s.price) * 100));
    show_supplier_customers(w);
    city.building_at(s.place)->show();
    show_satisfaction(w, kFaces, true, percent_fresh(s));
}
void show_supplier(gui::Window& w) {
    const int32_t place = game().shown_building()->place();
    int32_t& number = object_windows().supplier;
    int32_t i = 0;
    while (i < City::kSuppliers && played_city().supplier(i)->place != place) ++i;
    number = i;
    show_supplier_now(w);
}
void on_supplier_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    int32_t& number = object_windows().supplier;
    if (note == gui::Note::Answer) {
        if (id == kChooseSupplier) {
            number = game().dialog_value();
            show_supplier_now(w);
        } else if (id == kCustomersHaveChanged) show_supplier_customers(w);
        return;
    }
    if (note != gui::Note::Button) return;
    switch (id) {
    case kHelp: help("In_Lieferant.txt", text_id::kSupplier); break;
    case kSupplierName: {
        List* const lines = new_list();
        for (int32_t i = 0; i < City::kSuppliers; ++i) add_line(*lines, played_city().supplier(i)->name, uint32_t(i));
        choose_from_list(game(), kChooseSupplier, texts()[text_id::kSupplier], texts()[text_id::kChooseSupplierOfWarehouse], lines, number, nullptr);
        break;
    }
    case kSupplierBefore:
    case kSupplierAfter:
        number = (number + (id == kSupplierBefore ? City::kSuppliers - 1 : 1)) % City::kSuppliers;
        show_supplier_now(w);
        break;
    default: break;
    }
}
} // namespace pc2::sim
