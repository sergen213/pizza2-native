#include <cmath>
#include "sim/restaurant_internal.h"

namespace pc2::sim {
namespace {
template <class Fits> Furniture* first(List& list, Fits fits) {
    for (int i = 0; i < list.count; ++i) if (Furniture* const f = list.at<Furniture>(i); f && fits(*f)) return f;
    return nullptr;
}
void remove_picture(Map& map, Map::Tile& tile) { ports().set_picture(map, tile, -1); }
constexpr int kLitterWidth = 16, kLitterHeight = 8; // half of it, on the picture
} // namespace

List* Restaurant::furniture_of(uint32_t kind) {
    List* const found = static_cast<List*>(host().allocate(sizeof(List)));
    found->create(0);
    for (int i = 0; i < furniture().count; ++i) if (Furniture* const f = furniture().at<Furniture>(i); uint32_t(game().kind_of(*f)) == kind) found->add(f);
    return found;
}
bool Restaurant::owns(Furniture* wanted) {
    for (int i = 0; i < furniture().count; ++i) if (furniture().at<Furniture>(i) == wanted) return true;
    return false;
}
Furniture* Restaurant::furniture_on(int tile) { return first(furniture(), [tile](Furniture& f) { return f.tile() == tile; }); }
Furniture* Restaurant::litter_on(int tile) { return first(litter(), [tile](Furniture& f) { return f.tile() == tile; }); }

// A chair takes two by two tiles. Is there something in front of it that is not broken?
bool Restaurant::stands_at_table(Furniture& chair) {
    if (game().kind_of(chair) != FurnitureKind::Chair) return false;
    const auto usable = [&](int column, int row) { Furniture* const f = furniture_at(chair.column() + column, chair.row() + row); return f && f->condition() > 0; };
    switch (ports().direction_of(chair, map()->tile(chair.tile()).contents->graphic())) {
    case 0: return usable(0, 4) || usable(1, 4) || usable(2, 4);
    case 1: return usable(4, 0) || usable(4, 1) || usable(4, 2);
    case 2: return usable(0, -2) || usable(1, -2) || usable(2, -2);
    case 3: return usable(-2, 0) || usable(-2, 1) || usable(-2, 2);
    }
    return false;
}
int Restaurant::count_usable_chairs() {
    constexpr int kShabby = 20;
    int count = 0;
    for (int i = 0; i < furniture().count; ++i) {
        Furniture* const f = furniture().at<Furniture>(i);
        count += f && game().kind_of(*f) == FurnitureKind::Chair && f->condition() > kShabby && stands_at_table(*f);
    }
    return count;
}
Furniture* Restaurant::find_free_chair(Person* guest, int reserve, int32_t* free) {
    Furniture* chairs[500];
    int count = 0;
    for (int i = 0; i < furniture().count; ++i) {
        Furniture* const f = furniture().at<Furniture>(i);
        if (f && game().kind_of(*f) == FurnitureKind::Chair && f->taken_by() < 1 && f->condition() > 0 && stands_at_table(*f)) chairs[count++] = f;
    }
    *free = count;
    if (!count) return nullptr;
    Furniture* const chair = chairs[random().in_range(0, uint32_t(count - 1))];
    if (reserve) chair->taken_by() = guest->id();
    return chair;
}

void Restaurant::add_furniture(Furniture* f, int column, int row) {
    room_rated() = 0;
    furniture().add(f);
    f->column() = column;
    f->row() = row;
    f->tile() = map()->columns() * row + column;
    check_equipment();
}
void Restaurant::remove_furniture(Furniture* f) {
    room_rated() = 0;
    furniture().remove_item(address_of(f));
    check_equipment();
}

// A repair costs a quarter of the damage, a broken piece its full price. value receives what the piece still brings.
double Restaurant::repair_price(Furniture& f, float* value) {
    const float price = float(ports().furniture_price(*game().type_of(f), player_of(company_of(*this))));
    if (value) *value = price;
    const int state = f.condition();
    if (state == Furniture::kNew) return 0;
    if (state < 1) {
        if (value) *value = 0;
        return price;
    }
    const double repair = (price - state * double(0.01f) * price) * 0.25;
    if (value) *value = float(truncated(price) - repair);
    return repair;
}
// Everything below a condition. Without really it only asks: the result tells whether there is something to do.
bool Restaurant::repair_all(int really, int below, float* price) {
    float sum = 0;
    for (int i = 0; i < furniture().count; ++i) if (Furniture& f = *furniture().at<Furniture>(i); f.condition() < below) sum = float(repair_price(f, nullptr) + sum);
    *price = sum;
    if (!really) return sum > 0;
    spend(int(Expense::Repairs), sum, false, kAll);
    bool replaced = false;
    for (int i = 0; i < furniture().count; ++i) {
        Furniture& f = *furniture().at<Furniture>(i);
        if (f.condition() >= below) continue;
        if (f.condition()) ports().set_condition(f, Furniture::kNew);
        else { ports().replace_broken(f, *map()); replaced = true; }
    }
    if (replaced) ports().change_reputation(company(), 5);
    return true;
}
void Restaurant::repair_by_manager() {
    float price;
    if (manager()) repair_all(1, least_condition(), &price);
}
bool Restaurant::repair(Furniture& f) {
    spend(int(Expense::Repairs), float(repair_price(f, nullptr)), false, kAll);
    ports().set_condition(f, Furniture::kNew);
    return true;
}
void Restaurant::sell(Furniture* f) {
    if (Map::Tile& tile = map()->tile(f->tile()); tile.contents) {
        ports().unlink(*f, *map());
        ports().clear_tile(*map(), tile);
        remove_picture(*map(), tile);
    }
    remove_furniture(f);
    float value;
    repair_price(*f, &value);
    earn(int(Income::Furniture), value, kAll);
    ports().destroy(f);
}
// Tables that stand together are drawn as one. The others have to look right again when one of them goes.
void Restaurant::sell_and_rejoin(Furniture* f) {
    List* const joined = ports().tables_joined_to(*map(), *f);
    ports().split_tables(*map(), joined);
    sell(f);
    delete_list(joined);
    ports().join_tables(*map(), *this);
}

// Every day. Better furniture lasts longer.
void Restaurant::wear_out() {
    constexpr int kWear[] = {11, 9, 7, 0, 0};
    for (int i = 0; i < furniture().count; ++i) {
        Furniture& f = *furniture().at<Furniture>(i);
        int left = f.condition() - kWear[game().type_of(f)->grade()];
        if (left < 0) {
            left = 0;
            ports().break_down(f, *this);
        }
        ports().set_condition(f, left);
    }
}

void Restaurant::clear_room(int keep_money) {
    Player& p = player_of(company_of(*this));
    Map& m = *map();
    float value = 0;
    remove_all_litter();
    while (furniture().count > 0) {
        Furniture* const f = furniture().at<Furniture>(0);
        List* const joined = ports().tables_joined_to(m, *f);
        ports().split_tables(m, joined);
        delete_list(joined);
        Map::Tile& tile = m.tile(f->tile());
        ports().clear_tile(m, tile);
        remove_picture(m, tile);
        remove_furniture(f);
        value = float(double(ports().furniture_value(*f, p)) + value);
        ports().destroy(f);
    }
    ports().join_tables(m, *this);
    if (!keep_money) earn(int(Income::Furniture), value, kAll);
    expel_intruders();
    room_rated() = 0;
    if (game().shown_map() == map()) m.changed() = 1;
    if (keep_money) return;
    warnings() |= EquipmentMissing;
    check_equipment();
}

void Restaurant::drop_litter() {
    if (!is_open(0)) return;
    int32_t type;
    FurnitureType* const t = ports().furniture_type(FurnitureKind::Litter, kNoStyle, 3, type);
    MapNode* const where = ports().random_node(*map());
    if (!where) return;
    void* const memory = host().allocate(Furniture::kBytes);
    Furniture& f = *ports().construct_furniture(memory, type, int(random().in_range(0, 7)));
    int column, row;
    ports().tile_of(*map(), *where, column, row);
    room_rated() = 0;
    litter().add(&f);
    f.column() = column;
    f.row() = row;
    f.tile() = map()->columns() * row + column;
    Map::Tile& tile = *map()->tile_at(column, row);
    const int picture = t->tiles(f.variant())[0];
    const Locked lock(game().map_lock());
    ports().set_picture(*map(), tile, picture);
    ports().redraw(*map(), tile, kLitterWidth, kLitterHeight);
}
void Restaurant::remove_litter(Furniture* f) {
    litter().remove_item(address_of(f));
    Map::Tile& tile = map()->tile(f->tile());
    remove_picture(*map(), tile);
    ports().redraw(*map(), tile, kLitterWidth, kLitterHeight);
}
void Restaurant::remove_all_litter() {
    if (!litter().count) return;
    while (litter().count > 0) {
        Furniture* const f = litter().at<Furniture>(0);
        Map::Tile& tile = map()->tile(f->tile());
        tile.contents->signs() = -1;
        remove_picture(*map(), tile);
        litter().remove_item(address_of(f));
        ports().destroy(f);
    }
    room_rated() = 0;
}
// Also tells in which of eight directions it lies.
MapNode* Restaurant::nearest_litter(MapNode& from, int32_t* tile, uint32_t* direction) {
    MapNode* nearest = nullptr;
    int shortest = 0;
    const int count = litter().count;
    for (int i = 0; i < count; ++i) {
        const int at = litter().at<Furniture>(i)->tile();
        MapNode* const node = map()->node(map()->tile(at).contents->node());
        const int length = ports().path_length(*map(), from, *node);
        if (i && length >= shortest) continue;
        shortest = length;
        nearest = node;
        *tile = at;
    }
    if (!nearest) return nullptr;
    const float dx = float(nearest->x() - from.x());
    float dy = float(nearest->y() - from.y());
    if (dy == 0) dy = 1;
    constexpr float kHalfTurn = 3.14159f, kFullTurn = 6.28318f, kEighthsPerRadian = 1.2732406f, kHalfAnEighth = 0.39269876f;
    double angle = std::atan(double(dx) / dy);
    if (dy < 0) angle += kHalfTurn;
    else if (dx < 0) angle += kFullTurn;
    *direction = uint32_t(truncated((angle + kHalfAnEighth) * kEighthsPerRadian) + 1) & 7;
    return nearest;
}

void Restaurant::start_furnishing(float money) {
    furniture_money() = money;
    furniture_moves()[0] = furniture_moves()[1] = 0;
}
void Restaurant::finish_furnishing() {
    const float money = furniture_money();
    if (money < 0) spend(int(Expense::Furniture), money, false, kAll);  // a negative expense: the money comes back
    if (money > 0) earn(int(Income::Furniture), money, kAll);
    start_furnishing(0);
}
} // namespace pc2::sim
