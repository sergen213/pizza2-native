// The stores of a restaurant, and baking and serving from them.
#include <cstring>
#include "sim/restaurant_internal.h"

namespace pc2::sim {
namespace {
constexpr int kBoxSprite = 0x65;
constexpr int kLowGrams = 50'000;
int random_index(int count) { return int(random().in_range(0, uint32_t(count - 1))); }
} // namespace

void Restaurant::create_stocks() {
    constexpr int kMostStocks = 80;
    Point places[Map::kMostStorePlaces];
    const int count = std::min(map()->store_places(places), kMostStocks);
    for (int i = 0; i < count; ++i) {
        Stock* const s = static_cast<Stock*>(host().allocate(sizeof(Stock)));
        *s = {};
        s->column = places[i].x;
        s->row = places[i].y;
        stocks().add(s);
    }
}
Stock* Restaurant::stock(int id) { return stocks().at<Stock>(id); }

// Errand boys who are about to fill one should not count, but the original compares their duty with the number of a job.
int Restaurant::choose_empty_stock() {
    constexpr int kMostStocks = 100;
    int empty[kMostStocks], count = 0;
    int32_t id = 0;
    for (int i = 0; i < stocks().count; ++i) {
        if (entry<Stock>(stocks(), i, id)->delivered) continue;
        bool in_work = false;
        for (int k = 0; k < staff().count && !in_work; ++k) {
            Employee& e = employee_at(staff(), k);
            in_work = e.profession() == Profession::ErrandBoy && int(e.duty()) == int(Job::FillStock) && e.person()->goal() == id;
        }
        if (!in_work) empty[count++] = i;
    }
    if (!count) return -1;
    stocks().find(empty[random_index(count)], &id);
    return id;
}
int Restaurant::choose_full_stock() {
    List full;
    full.create(0);
    for (int i = 0; i < stocks().count; ++i) {
        int32_t id;
        if (entry<Stock>(stocks(), i, id)->delivered) full.add(uint32_t(id));
    }
    const int chosen = full.count > 0 ? int(full.find(random_index(full.count))) : -1;
    full.destroy();
    return chosen;
}
// The stocks stand in two rows, back to back.
Node* Restaurant::beside_stock(Stock* s) {
    const int column = s->column + (stocks().id_of(address_of(s)) % 2 ? -3 : 3);
    return map()->node(Graph::Footpaths, map()->cell(column, s->row)->state->node);
}

void Restaurant::deliver(int id) {
    Stock* const s = stock(id);
    if (!s) return;
    s->delivered = 1;
    Map& m = *map();
    Cell& cell = *m.cell(s->column, s->row);
    m.put_sprite(cell, kBoxSprite, kObjects);
    int32_t type = id;
    find_furniture_type(game(), int32_t(FurnitureKind::IngredientBox), kNoStyle, 3, &type);
    Furniture& box = *new_furniture(type, 0);
    box.column() = s->column;
    box.row() = s->row;
    box.tile() = cell.state->number;
    furniture().add(&box);
    m.changed() = 1;
    stocks_changed();
    check_stock();
}
void Restaurant::clear_stock(Stock& s) {
    s.delivered = 0;
    Map& m = *map();
    m.put_sprite(*m.cell(s.column, s.row), kNoSprite, kObjects);
    m.changed() = 1;
    if (Furniture* const box = furniture_at(s.column, s.row)) {
        remove_furniture(box);
        if (game().shown_furniture().get() != box) host().release_forgotten(box);
    }
}
void Restaurant::stocks_changed() {
    int grams = 0;
    for (int i = stocks().count - 1; i >= 0; --i) {
        Stock& s = *stocks().at<Stock>(i);
        if (s.grams <= 0) clear_stock(s);
        if (s.delivered) grams += s.grams;
    }
    if (grams >= kLowGrams) sold_out_told() = 0;
    if (game().shown_restaurant().get() == this) tell_window(game().page(), kStockWasDelivered);
    check_stock();
}

int Restaurant::remove_stock(int id) {
    Stock* const s = stock(id);
    if (!s) return 0;
    stocks().remove(id);
    spend(int(Expense::Ingredients), float(sim::empty_stock(game(), *s, company_of(*this))), false, kAll);
    host().release(s);
    return 1;
}
void Restaurant::remove_all_stocks() { while (stocks().count > 0) remove_stock(0); }
void Restaurant::throw_away(int id) {
    Stock* const s = stock(id);
    if (!s || !s->delivered) return;
    if (const double price = sim::empty_stock(game(), *s, company_of(*this)); price > 0) spend(int(Expense::Ingredients), float(price), false, kAll);
    stocks_changed();
}
void Restaurant::throw_away_stale(int freshness) {
    for (int i = 0; i < stocks().count; ++i) if (const Stock& s = *stocks().at<Stock>(i); s.delivered && s.freshness <= freshness * 10) throw_away(i);
}
int Restaurant::mean_freshness() {
    int sum = 0, count = 0;
    for (int i = 0; i < stocks().count; ++i) if (const Stock& s = *stocks().at<Stock>(i); s.delivered) { sum += s.freshness; ++count; }
    return count ? sum / 10 / count : 0;
}
double Restaurant::ingredient_factor() {
    if (const Stock* const s = stock(0); s && s->delivered) return s->price;
    Company& c = company_of(*this);
    City& town = *game().city(city());
    Warehouse* const w = c.warehouse_for(this);
    return c.ingredient_price(town, w && w->supplier() >= 0 ? &town.suppliers()[w->supplier()] : nullptr);
}

int Restaurant::bake(Order* order, int /*always 1*/) {
    if (!order) return 0;
    Person& guest = *game().people().at<Person>(order->guest);
    constexpr int kWhole = 100, kDouble = 200;
    const int wanted = guest.role() == Role::FatMan ? kDouble : kWhole;
    const int tip = std::max((rating(guest.guest_group(), true) - guest.expected_rating()) >> 1, 0);
    Recipe& recipe = *order->recipe;
    const int32_t* const amounts = &recipe.amount(0);
    int grams = 0, in_store = 0;
    for (int i = 0; i < kIngredients; ++i) grams += amounts[i];
    const int piles = stocks().count;
    for (int i = 0; i < piles; ++i) if (const Stock& s = *stocks().at<Stock>(i); s.delivered) in_store += s.grams;
    const int count = in_store < wanted * grams ? in_store / grams : wanted;
    if (!count) return 0;

    double gram_price = 0;
    for (int i = 0; i < kIngredients; ++i) gram_price += game().ingredient(i)->price() * amounts[i] * 0.001;
    gram_price /= grams;
    double cost = 0;
    for (int missing = count * grams; missing > 0;) { // the least fresh first
        Stock* oldest = nullptr;
        for (int i = 0; i < piles; ++i) {
            Stock* const s = stocks().at<Stock>(i);
            if (s->delivered && s->grams && (!oldest || s->freshness < oldest->freshness)) oldest = s;
        }
        if (!oldest) break;
        const int taken = std::min(oldest->grams, missing);
        missing -= taken;
        oldest->grams -= taken;
        cost += double(oldest->price) * taken * gram_price;
    }
    const double paid = purchase_factor() * cost, haggled = paid - cost;
    if (const int difference = truncate(haggled); difference > 0) spend(int(Expense::Purchasing), float(difference), false, kAll);
    else earn(int(Income::Other), float(-difference), kAll);
    spend(int(guest.state() == State::WaitingForCourier ? Expense::FreeMeals : Expense::Ingredients), float(paid - haggled), false, kAll);

    const double revenue = double(count) * order->price * (tip + 100.0) * 0.01;
    order->sale = {.count = count, .profit = float(revenue - paid + 0.5), .revenue = float(revenue + 0.5), .wanted = wanted,
               .day = std::min<int>(game().clock().days, 99), .restaurant = number(), .group = order->guest_group};
    stocks_changed();
    recipe.add_sale(order->sale);
    return count;
}
void Restaurant::add_served(Order* o) {
    o->recipe = nullptr;
    served().add(o);
}
Order* Restaurant::order_of(int guest) {
    for (int i = 0; i < served().count; ++i) if (Order* const o = served().at<Order>(i); o->guest == guest) return o;
    return nullptr;
}
void Restaurant::remove_served(Person& guest) {
    Order* const o = order_of(guest.id());
    if (!o) return;
    served().remove_item(address_of(o));
    host().release_forgotten(o);
}
} // namespace pc2::sim
