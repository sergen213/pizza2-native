#include "sim/furniture.h"
#include <algorithm>
#include "sim/map.h"
#include "sim/map_ports.h"
#include "sim/restaurant.h"
#include "sim/rounding.h"
#include "sim/stream.h"
#include "sim/window_events.h"

namespace pc2::sim {
namespace {
// Sprites of broken furniture, each with one for every direction.
constexpr int32_t kBrokenChair = 0x5d, kLastBrokenChair = 0x60, kBrokenTable = 0x61, kLastBrokenTable = 0x64;
constexpr int32_t kObjects = 1;                             // layer of a cell
void redraw_sprite(Map& map, const Cell& cell, Sprite* sprite, int32_t margin) {
    if (!sprite) return;
    const Point place = map.place_in_view(cell, *sprite), inside = sprite->position();
    const Size size = sprite->picture();
    const int32_t left = place.x + inside.x - margin, top = place.y + inside.y - margin;
    map_ports().changed_area().add({left, top, left + size.width + 2 * margin, top + size.height + 2 * margin});
}
constexpr int32_t kMargin = 10;
} // namespace

int32_t FurnitureType::direction_of(int32_t sprite, int32_t variant) {
    const int16_t* const all = tiles(variant);
    const int16_t* const found = std::find(all, all + 6, sprite);
    return found == all + 6 ? -1 : int32_t(found - all);
}
int32_t FurnitureType::chair_marks(int32_t sprite, int32_t variant) {
    const int32_t direction = direction_of(sprite, variant);
    return direction == 2 || direction == 3 ? tiles(variant)[direction + 2] : -1;
}

void Furniture::create(int32_t new_type, int32_t new_variant) {
    type() = new_type;
    variant() = new_variant;
    condition() = kNew;
    taken_by() = 0;
    sprite() = column() = row() = -1;
    tile() = 0;
}
double Furniture::price(Player& buyer) {
    FurnitureType* const t = type_of();
    return t ? t->price(&buyer) : 0;
}
Furniture::Worth Furniture::worth(Player& owner) {
    const double when_new = price(owner);
    if (condition() == kNew) return {truncate(when_new), 0};
    if (condition() <= 0) return {0, truncate(when_new)};
    const int32_t left = truncate(condition() * 0.01 * when_new), repair = truncate(when_new - left) / 4;
    return {truncate(when_new) - repair, repair};
}
FurnitureType* Furniture::type_of() { return map_ports().furniture_types().at<FurnitureType>(type()); }
void Furniture::save(Writer& w) {
    for (int32_t* const f : {&type(), &variant(), &condition(), &taken_by(), &sprite(), &column(), &row(), &tile()}) w.put(*f);
}
void Furniture::load(Reader& r) {
    for (int32_t* const f : {&type(), &variant(), &condition(), &taken_by(), &sprite(), &column(), &row(), &tile()}) r.get(*f);
    if (taken_by() < 3) taken_by() = 0;                     // no person has such a number
}
void Furniture::set_condition(uint8_t value) {
    condition() = value;
    constexpr int32_t kFurniturePage = 11;
    if (Game& g = game(); g.shown_furniture().get() == this && g.page_state() == kFurniturePage) tell_window(g.page(), kConditionHasChanged);
}
void Furniture::repair(Map& map) {
    if (condition() > 0) return;
    Cell& cell = *map.cell(column(), row());
    set_condition(kNew);
    map.put_sprite(cell, sprite(), kObjects);
    if (FurnitureType* const t = type_of(); kind() == FurnitureType::kChair) cell.state->marks = t->chair_marks(sprite(), variant());
    redraw_sprite(map, cell, map_ports().library().sprite(sprite()), kMargin);
}
void Furniture::break_down(Restaurant& restaurant) {
    if (!restaurant.map()) return;
    Map& map = *restaurant.map();
    FurnitureType& t = *type_of();
    Cell& cell = *map.cell(column(), row());
    const int32_t shown = cell.state->object.sprite;
    if (shown >= kBrokenChair && shown <= kLastBrokenTable) return;
    sprite() = shown;
    const int32_t direction = t.direction_of(shown, variant());
    const bool looks_like_table = t.kind() == FurnitureType::kTable || (t.kind() != FurnitureType::kChair && t.width() == 4);
    const int32_t broken = looks_like_table ? std::min(kBrokenTable + direction, kLastBrokenTable) : std::min(kBrokenChair + direction, kLastBrokenChair);
    if (t.kind() == FurnitureType::kChair) restaurant.lose_chair(*this);
    set_condition(0);
    clear_marks(cell);
    map.put_sprite(cell, broken, kObjects);
    redraw_sprite(map, cell, map_ports().library().sprite(shown), kMargin);
}
void Furniture::redraw(Map& map) {
    const Cell& cell = *map.cell(tile());
    redraw_sprite(map, cell, map_ports().library().sprite(cell.state->object.sprite), 0);
}
} // namespace pc2::sim
