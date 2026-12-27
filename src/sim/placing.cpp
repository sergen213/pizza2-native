// Putting furniture into a room with the mouse.
#include "sim/placing.h"
#include <cstdlib>
#include "sim/building.h"
#include "sim/figure.h"
#include "sim/furniture.h"
#include "sim/game.h"
#include "sim/game_windows.h"
#include "sim/gui_element.h"
#include "sim/lock.h"
#include "sim/map.h"
#include "sim/map_ports.h"
#include "sim/new_list.h"
#include "sim/person.h"
#include "sim/restaurant.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
Building* building_of_shown(Game& g) { return g.shown_restaurant() ? g.shown_restaurant()->building().get() : nullptr; }
bool contains(const List& cells, const Cell* cell) {
    for (int32_t i = 0; i < cells.count; ++i) if (cells.at<Cell>(i) == cell) return true;
    return false;
}
} // namespace

bool can_stand(Game& g, PlaceToStand place, bool checks_people) {
    if (g.placed_type() == -1) return false;
    if (!g.shown_map()) {                                   // while the view is closed the mouse can still move; the original crashes
        g.can_be_placed() = 0;
        return false;
    }
    Map& map = *g.shown_map();
    const auto is_outside = [&g](int32_t x, int32_t y) {
        constexpr int32_t kEdge = 30;
        const Size view = window_ports().map_view();
        if (x >= 0 && x <= view.width - kEdge && y >= 0 && y <= view.height) return false;
        g.can_be_placed() = 0;
        return true;
    };
    int32_t column = place.x, row = place.y;
    if (!place.is_cell) {
        if (is_outside(place.x, place.y)) return false;
        const int32_t number = map.cell_at(place.x, place.y, Map::From::View)->state->number;
        column = number % map.columns();
        row = number / map.columns();
    } else {
        if (place.mouse_x != -1 && place.mouse_y != -1 && is_outside(place.mouse_x, place.mouse_y)) return false;
        Cell* const cell = map.cell(column, row);
        if (!cell || !cell->state) return false;
    }
    g.can_be_placed() = 1;
    FurnitureType& type = *g.furniture_types().at<FurnitureType>(g.placed_type());
    {
        const WorkList cells(map.cells_under(type, column, row));
        for (int32_t i = 0; i < cells->count; ++i) {
            const CellState& state = *cells->at<Cell>(i)->state;
            const int32_t floor = state.ground.sprite;
            if (!(type.kind() == int32_t(FurnitureKind::Oven) ? is_kitchen(floor) : is_for_guests(floor)) || floor < 0 || state.object.sprite != kNoSprite)
                return false;
        }
    }
    const WorkList cells(map.cells_under(type, column, row));
    return !is_in_the_way(g, *cells) && !(checks_people && blocks_people(g, *cells));
}

bool is_in_the_way(Game& g, const List& cells) {
    Building* const building = building_of_shown(g);
    if (!building) return true;
    constexpr int32_t kSteps = 3;                           // that somebody goes next
    // A step without a node keeps the cell of the person before. The original forgot to clear it.
    const Cell* next[kSteps] = {};
    for (int32_t i = 0; i < building->visitors().count; ++i) {
        Person* const p = building->visitor(i);
        if (!p || !p->is_moving()) continue;
        const Cell* const stands_on = p->cell();
        Figure& figure = *p->figure();
        if (figure.path_position() == -1) for (const Cell*& cell : next) cell = nullptr;
        else for (int32_t s = 0; s < kSteps; ++s) if (const Node* const node = figure.path().at(figure.path_position() + s))
            next[s] = p->map()->cell(node->cell);
        if (contains(cells, stands_on)) return true;
        for (const Cell* cell : next) if (cell && contains(cells, cell)) return true;
    }
    return false;
}
bool blocks_people(Game& g, List& cells) {
    Building* const building = building_of_shown(g);
    if (!building) return true;
    for (int32_t i = 0; i < building->visitors().count; ++i)
        if (Person* const p = building->visitor(i); p && (p->loses_way(cells) || p->loses_exit(cells))) return true;
    return false;
}

void turn_placed(Game& g) {
    auto* const type = g.furniture_types().at<FurnitureType>(g.placed_type());
    if (!type) return;
    int32_t& direction = g.placed_direction();
    if (++direction > 3 || type->tiles(g.placed_variant())[direction] == -1) direction = 0;
}
bool press_while_furnishing(Game& g, int32_t note) {
    constexpr int32_t kFurnishingPage = 3, kChoosesFurniture = 11, kStillAClick = 10;       // dots
    static Point pressed_at;                                // the corner of the view then
    const bool down = note == int32_t(gui::Note::GraphicRightPress);
    if (!down && note != int32_t(gui::Note::GraphicRightRelease)) return false;
    if (g.view() != Game::RestaurantView || (g.page_number(Game::RestaurantView) != kFurnishingPage && g.page_state() != kChoosesFurniture)) return false;
    if (down) {
        pressed_at = {g.shown_map()->view_x(), g.shown_map()->view_y()};
        return true;
    }
    if (g.placed_type() == -1) return false;
    auto& type = *g.furniture_types().at<FurnitureType>(g.placed_type());
    if (std::abs(pressed_at.x - g.shown_map()->view_x()) >= kStillAClick || std::abs(pressed_at.y - g.shown_map()->view_y()) >= kStillAClick) return true;
    const Locked figures(g.figures_lock());
    turn_placed(g);
    g.shown_map()->ghost_sprite() = type.tiles(g.placed_variant())[g.placed_direction()];
    return true;
}
bool take_away(Game& g, Restaurant& r, Furniture& f) {
    Building* const building = r.building().get();
    if (!building) return false;
    g.pause();
    {
        const WorkList cells(g.shown_map()->cells_under(f));
        g.shown_map()->block(*cells);
    }
    for (int32_t i = 0; i < building->visitors().count; ++i) if (Person* const p = building->visitor(i)) p->avoid_obstacles();
    g.resume();
    return true;
}
bool is_in_use(Restaurant& r, Furniture& f) {
    if (f.kind() == FurnitureType::kChair) return f.taken_by() > 0;
    if (f.kind() != FurnitureType::kTable) return false;
    constexpr struct { int8_t column, row; } kChairs[] = {{-2, -4}, {-1, -4}, {0, -4}, {2, -2}, {2, -1}, {2, 0}, {-2, 2}, {-1, 2}, {0, 2}, {-4, -2}, {-4, -1},
        {-4, 0}};
    for (const auto& c : kChairs) if (Furniture* const chair = r.furniture_at(f.column() + c.column, f.row() + c.row); chair && chair->taken_by() > 0)
        return true;
    return false;
}
} // namespace pc2::sim
