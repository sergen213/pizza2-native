#include <cstring>
#include "sim/restaurant_internal.h"

namespace pc2::sim {
namespace {
constexpr int kBoxGraphic = 0x65;
constexpr int kLowGrams = 50'000;
int random_index(int count) { return int(random().in_range(0, uint32_t(count - 1))); }
} // namespace

void Restaurant::create_stocks() {
    int32_t places[160];
    const int count = ports().find_store_tiles(*map(), places);
    for (int i = 0; i < count; ++i) {
        Stock* const s = static_cast<Stock*>(host().allocate(sizeof(Stock)));
        *s = {};
        s->column = places[i * 2];
        s->row = places[i * 2 + 1];
        stocks().add(s);
    }
}
Stock* Restaurant::stock(int id) { return stocks().at<Stock>(id); }

// One that nobody is about to fill.
int Restaurant::choose_empty_stock() {
    int empty[100], count = 0;
    int32_t id = 0;
    for (int i = 0; i < stocks().count; ++i) {
        if (entry<Stock>(stocks(), i, id)->delivered) continue;
        bool in_work = false;
        for (int k = 0; k < staff().count && !in_work; ++k) {
            Employee& e = employee_at(staff(), k);
            in_work = e.job() == Job::Helper && e.duty() == Employee::Restock && game().person_of(e)->target() == id;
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
MapNode* Restaurant::beside_stock(Stock* s) {
    const int column = s->column + (stocks().id_of(address_of(s)) % 2 ? -3 : 3);
    return map()->node(map()->tile_at(column, s->row)->contents->node());
}

void Restaurant::deliver(int id) {
    Stock* const s = stock(id);
    if (!s) return;
    s->delivered = 1;
    Map& m = *map();
    Map::Tile& tile = *m.tile_at(s->column, s->row);
    ports().set_picture(m, tile, kBoxGraphic);
    int32_t type = id;
    ports().furniture_type(FurnitureKind::IngredientBox, kNoStyle, 3, type);
    Furniture& box = *ports().construct_furniture(host().allocate(Furniture::kBytes), type, 0);
    box.column() = s->column;
    box.row() = s->row;
    box.tile() = tile.contents->index();
    furniture().add(&box);
    m.changed() = 1;
    stocks_changed();
    check_stock();
}
void Restaurant::clear_stock(Stock& s) {
    s.delivered = 0;
    Map& m = *map();
    ports().set_picture(m, *m.tile_at(s.column, s.row), -1);
    m.changed() = 1;
    if (Furniture* const box = furniture_at(s.column, s.row)) remove_furniture(box);
}
void Restaurant::stocks_changed() {
    int grams = 0;
    for (int i = stocks().count - 1; i >= 0; --i) {
        Stock& s = *stocks().at<Stock>(i);
        if (s.grams <= 0) clear_stock(s);
        if (s.delivered) grams += s.grams;
    }
    if (grams >= kLowGrams) sold_out_told() = 0;
    if (game().shown_restaurant().get() == this) ports().notify(RestaurantPorts::Notice::Stock);
    check_stock();
}

int Restaurant::remove_stock(int id) {
    Stock* const s = stock(id);
    if (!s) return 0;
    stocks().remove(id);
    spend(int(Expense::Ingredients), float(ports().empty_stock(*s, company_of(*this))), false, kAll);
    host().release(s);
    return 1;
}
void Restaurant::remove_all_stocks() { while (stocks().count > 0) remove_stock(0); }
void Restaurant::throw_away(int id) {
    Stock* const s = stock(id);
    if (!s || !s->delivered) return;
    if (const double price = ports().empty_stock(*s, company_of(*this)); price > 0) spend(int(Expense::Ingredients), float(price), false, kAll);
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
    return ports().market_factor(company_of(*this), *game().city(city()), *this);
}

int Restaurant::bake(Order* o, int /*always 1*/) {
    if (!o) return 0;
    Person& guest = *game().people().at<Person>(o->guest);
    const int wanted = guest.kind() == Person::GroupGuest ? 200 : 100;
    const int tip = std::max((rating(guest.guest_type(), true) - guest.expected_rating()) >> 1, 0);
    Pizza& pizza = *o->pizza;
    const int type = o->guest_type;
    const int32_t* const amounts = ports().pizza_amounts(pizza);
    int grams = 0, in_store = 0;
    for (int i = 0; i < kIngredients; ++i) grams += amounts[i];
    const int piles = stocks().count;
    for (int i = 0; i < piles; ++i) if (const Stock& s = *stocks().at<Stock>(i); s.delivered) in_store += s.grams;
    const int count = in_store < wanted * grams ? in_store / grams : wanted;
    if (!count) return 0;

    double gram_price = 0;
    for (int i = 0; i < kIngredients; ++i) gram_price += game().ingredient(i).price() * amounts[i] * 0.001;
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
    if (const int difference = truncated(haggled); difference > 0) spend(int(Expense::Purchasing), float(difference), false, kAll);
    else earn(int(Income::Other), float(-difference), kAll);
    spend(int(guest.activity() == Person::Complaining ? Expense::FreeMeals : Expense::Ingredients), float(paid - haggled), false, kAll);

    const double revenue = double(count) * o->price * (tip + 100.0) * 0.01;
    o->revenue = float(revenue + 0.5);
    o->count = count;
    o->wanted = wanted;
    o->profit = float(revenue - paid + 0.5);
    o->day = std::min<int>(game().clock().days, 99);
    o->sold_to_type = type;
    o->restaurant = number();
    stocks_changed();
    ports().remember_sale(pizza, *o, *this);
    return count;
}
void Restaurant::add_served(Order* o) {
    o->pizza = nullptr;
    served().add(o);
}
Order* Restaurant::order_of(int guest) {
    for (int i = 0; i < served().count; ++i) if (Order* const o = served().at<Order>(i); o->guest == guest) return o;
    return nullptr;
}
void Restaurant::remove_served(Person& guest) { if (Order* const o = order_of(guest.id())) served().remove_item(address_of(o)); } // never freed
} // namespace pc2::sim
