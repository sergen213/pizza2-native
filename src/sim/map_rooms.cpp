// What stands in the rooms of a restaurant.
#include "sim/employee.h"
#include "sim/furniture.h"
#include "sim/host.h"
#include "sim/map.h"
#include "sim/map_ports.h"
#include "sim/person.h"
#include "sim/restaurant.h"

namespace pc2::sim {
List* Map::cells_under(Furniture& piece) {
    // The first cell is where the piece itself is noted. Other widths do not exist; they give an empty list.
    static constexpr struct { int8_t column, row; } kTwo[] = {{0, 0}, {1, 0}, {0, 1}, {1, 1}},
        kThree[] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1}},
        kFour[] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1}, {-2, 1}, {-2, 0}, {-2, -1}, {-2, -2}, {-1, -2}, {0, -2},
        {1, -2}};
    auto* const list = static_cast<List*>(host().allocate(sizeof(List)));
    list->create(0);
    const auto add = [&](const auto& offsets) { for (const auto o : offsets) list->add(cell(piece.column() + o.column, piece.row() + o.row)); };
    switch (piece.type_of()->width()) {
    case 2: add(kTwo); break;
    case 3: add(kThree); break;
    case 4: add(kFour); break;
    }
    return list;
}
List* Map::cells_under(FurnitureType& type, int32_t column, int32_t row) {
    auto* const piece = static_cast<Furniture*>(host().allocate(Furniture::kBytes));
    piece->vtable() = host().vtable(Class::Furniture);
    piece->create(map_ports().furniture_types().position_of(address_of(&type)), 0);
    piece->column() = column;
    piece->row() = row;
    List* const list = cells_under(*piece);
    host().release(piece);
    return list;
}
void Map::mark_furniture(Restaurant& restaurant) {
    for (int32_t i = 0; i < cell_count(); ++i)
        if (CellState* const s = cell(i)->state.get(); s && s->object.sprite == kTaken) s->object.sprite = kNoSprite;
    for (int32_t i = 0; i < restaurant.furniture().live; ++i) {
        auto* const piece = restaurant.furniture().at<Furniture>(i);
        if (!piece || !piece->type_of()) continue;
        Cell* const own = cell(piece->column(), piece->row());
        if (!own) continue;
        if (piece->kind() == FurnitureType::kChair) own->state->marks = piece->type_of()->chair_marks(own->state->object.sprite, piece->variant());
        List* const under = cells_under(*piece);
        for (int32_t k = 0; k < under->live; ++k)
            if (int32_t& sprite = under->at<Cell>(k)->state->object.sprite; sprite == kNoSprite) sprite = kTaken;
        under->clear();
        under->destroy();
        host().release(under);
    }
}
bool Map::somebody_goes_to(Restaurant& restaurant, const Cell& target) {
    for (int32_t i = 0; i < restaurant.staff().live; ++i) {
        const int32_t id = (*restaurant.staff().at<Ptr<Employee>>(i))->person_id();
        Person& person = *map_ports().people().at<Person>(id);
        if (person.map().get() != this) continue;
        Figure& figure = *person.figure();
        int32_t x = 0, y = 0;
        figure.animations()->position(figure.animation(), x, y);
        const Cell* const at = figure.path_position() == Figure::kNoPath ? cell_at(x + feet_x(), y + feet_y(), From::Map)
                                                                        : cell(figure.path().at(figure.path().count - 1)->cell);
        if (at == &target) return true;
    }
    return false;
}
int32_t* Map::random_kitchen_cell(Restaurant& restaurant) {
    for (;;) {
        NumberList& all = *kitchen();
        int32_t* const number = &all.numbers[int32_t(random().in_range(1, uint32_t(all.count))) - 1];
        const Cell& c = *cell(*number);
        if (c.state->node != -1 && c.state->walkable && !somebody_goes_to(restaurant, c)) return number;
    }
}
} // namespace pc2::sim
