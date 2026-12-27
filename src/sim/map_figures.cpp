// People, cars and planes on a map.
#include "sim/map.h"
#include <algorithm>
#include "sim/ad_campaign.h"
#include "sim/car.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/map_ports.h"

namespace pc2::sim {
namespace {
constexpr int32_t kNoCell = -1, kNotWaiting = -1, kPatience = 200; // calls a car waits before it gives up
Heading heading_to(const Node& from, const Node& to) {
    if (to.x < from.x) return to.y < from.y ? Heading::UpLeft : to.y > from.y ? Heading::DownLeft : Heading::Left;
    if (to.x > from.x) return to.y < from.y ? Heading::UpRight : to.y > from.y ? Heading::DownRight : Heading::Right;
    return to.y < from.y ? Heading::Up : Heading::Down;
}
} // namespace

// ---- list of figures -----------------------------------------------------------------------------------------
void Map::add_figure(Figure& figure) {
    Ptr<Figure>* end = &figures();
    while (*end) end = &(*end)->next();
    *end = &figure;
    figure.next() = nullptr;
}
bool Map::remove_figure(Figure& figure) {
    if (!figures()) return false;
    leave_cells(figure);
    for (Ptr<Figure>* i = &figures(); *i; i = &(*i)->next()) {
        if (i->get() != &figure) continue;
        *i = figure.next();
        return true;
    }
    return false;
}
void Map::restart_clocks() {
    for (Figure* f = figures().get(); f; f = f->next().get()) f->animations()->restart_clock(f->animation());
}
int32_t Map::baseline(Figure& figure) {
    int32_t x, y = 0;
    figure.animations()->position(figure.animation(), x, y);
    return y + (figure.is_car() ? kWheelsY : feet_y());
}
void Map::put_in_drawing_order(Cell& c, Figure& figure) {
    const int32_t own = baseline(figure);
    Ptr<Figure>* i = &c.state->figures;
    while (*i && baseline(**i) <= own) i = &(*i)->next_on_cell();
    figure.next_on_cell() = i->get();
    *i = &figure;
}

// ---- right of way --------------------------------------------------------------------------------------------
void Map::claim(Cell& c, int32_t& number) {
    if (c.state->claimed) return;
    c.state->claimed = 1;
    number = c.state->number;
}
void Map::give_up_claims(Figure& figure) {
    for (int32_t* const number : {&figure.claimed_cell(), &figure.claimed_next_cell()}) {
        if (*number == kNoCell) continue;
        if (CellState* const s = cell(*number)->state.get()) s->claimed = 0;
        *number = kNoCell;
    }
}
bool Map::claimed_by_other(Cell& c, const Figure& figure, int32_t& number, bool* taken_over) {
    auto& f = const_cast<Figure&>(figure);
    CellState& s = *c.state;
    number = kNoCell;
    if (taken_over) *taken_over = false;
    if (!s.claimed || s.number == f.claimed_cell() || s.number == f.claimed_next_cell()) return false;
    if (f.times_waited() <= kPatience) {
        number = s.number;
        return true;
    }
    s.claimed = 0;
    if (taken_over) *taken_over = true;
    return false;
}
bool Map::car_can_start(const Node& start) {
    if (start.link_count() != 1) return false;
    Cell* const here = cell(start.cell);
    return !here->state->claimed && !first_cell_of_way(start)->state->claimed;
}
Cell* Map::first_cell_of_way(const Node& end) {
    const Node& next = *node(Graph::Roads, *std::ranges::find_if(end.links, [](int16_t l) { return l != -1; }));
    return neighbour(cell(end.cell), side_of(heading_to(end, next)));
}
void Map::claim_start(const Node& start, Figure& figure) {
    if (!car_can_start(start)) return;
    claim(*cell(start.cell), figure.claimed_cell());
    claim(*first_cell_of_way(start), figure.claimed_next_cell());
    figure.blocked_cell() = figure.blocked_next_cell() = kNoCell;
}
void Map::leave_cells(Figure& figure) {
    for (int32_t* const number : {&figure.cell(), &figure.next_cell()}) {
        if (*number == kNoCell) continue;
        CellState* const s = cell(*number)->state.get();
        if (!figure.is_car()) --s->people;
        else if (s && s->cars > 0) --s->cars;   // cars == -1 is no road
        *number = kNoCell;
    }
}
Cell* Map::standing_on(const Figure& figure, int32_t x, int32_t y) {
    return figure.is_car() ? cell_at(x + kWheelsX, y + kWheelsY, From::Map) : cell_at(x + feet_x(), y + feet_y(), From::Map);
}
void Map::enter_cells(Figure& figure, int32_t x, int32_t y) {
    leave_cells(figure);
    if (is_room()) return;
    Cell* const here = standing_on(figure, x, y);
    if (figure.is_car()) give_up_claims(figure);
    const auto enter = [&](Cell* c, int32_t& number, int32_t& claimed) {
        if (!c || !c->state) return;                        // outside of the visible part; the original crashes, also in way_is_blocked()
        CellState& s = *c->state;
        if (figure.is_car()) {
            claim(*c, claimed);
            if (s.people || s.cars < 0) return;
            ++s.cars;
        } else {
            if (s.cars) return;
            ++s.people;
        }
        number = s.number;
    };
    enter(here, figure.cell(), figure.claimed_cell());
    if (here && here->state) enter(neighbour(here, side_of(figure.heading())), figure.next_cell(), figure.claimed_next_cell());
}
bool Map::way_is_blocked(Figure& figure, int32_t x, int32_t y) {
    if (is_room()) return false;
    bool blocked = false;
    const auto look = [&](Cell* c, int32_t& awaited) {
        if (!c || !c->state) return;                        // nobody else is there
        const CellState& s = *c->state;
        if ((figure.is_car() ? s.people : s.cars) > 0) {
            blocked = true;
            awaited = s.number;
        }
        // Both cells are noted in the same place, so only a claim of the next one is remembered.
        if (figure.is_car() && claimed_by_other(*c, figure, figure.blocked_cell())) blocked = true;
    };
    Cell* const here = standing_on(figure, x, y);
    look(here, figure.awaited_cell());
    if (here && here->state) look(neighbour(here, side_of(figure.heading())), figure.awaited_next_cell());
    return blocked;
}
bool Map::must_wait(Figure& figure) {
    // The last cell that is looked at decides. When one is free the figure starts, and stops again where the next one is not.
    bool wait = false;
    // Who arrives in the moment in which the way becomes free still waits for it afterwards. The original then lets him go on without a way: he goes straight
    // on until he leaves the map, and it crashes. A car would never get a new way again.
    const auto start = [&] { if (figure.path_position() != Figure::kNoPath) figure.go_on(); };
    const auto go_on = [&] {
        start();
        figure.waiting_side() = kNotWaiting;
        wait = false;
    };
    if (!figure.is_car()) {
        for (int32_t* const number : {&figure.awaited_cell(), &figure.awaited_next_cell()}) {
            if (*number < 0 || cell(*number)->state->cars) continue;
            *number = kNoCell;
            go_on();
        }
        return false;
    }
    ++figure.times_waited();
    Cell* const blocked = figure.blocked_cell() < 0 ? nullptr : cell(figure.blocked_cell());
    Cell* const blocked_next = figure.blocked_next_cell() < 0 ? nullptr : cell(figure.blocked_next_cell());
    for (int32_t* const number : {&figure.awaited_cell(), &figure.awaited_next_cell()}) {
        if (*number < 0) continue;
        wait = cell(*number)->state->people;
        if (wait) continue;
        *number = kNoCell;
        go_on();
    }
    const auto look = [&](Cell& c, int32_t& number) {
        bool taken_over;
        wait = claimed_by_other(c, figure, number, &taken_over);
        if (wait) return;
        if (!taken_over) start();
        figure.waiting_side() = kNotWaiting;
    };
    if (blocked) look(*blocked, figure.blocked_cell());
    if (blocked_next) look(*blocked_next, figure.blocked_next_cell());
    if (wait) return true;
    const int32_t waited = figure.times_waited();
    figure.times_waited() = -1;
    if (waited <= kPatience) return false;
    give_up_claims(figure);
    static_cast<Car*>(figure.car().get())->move_somewhere();
    return true;
}

// ---- walking -------------------------------------------------------------------------------------------------
bool Map::walk_on(Figure& figure, uint32_t now, bool& arrived) {
    AnimationSet& set = *figure.animations();
    AnimationSet::Position ahead{};
    bool ignored;
    set.preview(figure.animation(), now, ahead, ignored);
    const int32_t x = whole(ahead.x), y = whole(ahead.y);
    if (way_is_blocked(figure, x, y)) {
        figure.waiting_side() = int32_t(side_of(figure.heading()));
        leave_cells(figure);
        figure.stop();
        return false;
    }
    set.advance(figure.animation(), now, &ahead, &arrived);
    enter_cells(figure, x, y);
    return true;
}
void Map::ride_to_next_station(Figure& figure) {
    leave_cells(figure);
    figure.stop();
    ++figure.path_position();
    figure.previous_node() = figure.node() = figure.path_node(0);
    const Node& station = *figure.node();
    figure.animations()->set_position(figure.animation(), station.x - feet_x(), station.y - feet_y());
    Rect& drawn = figure.drawn();
    drawn.left -= view_x();
    drawn.right -= view_x();
    drawn.top -= view_y();
    drawn.bottom -= view_y();
    map_ports().changed_area().add(drawn);
}
void Map::turn_to_next_node(Figure& figure, const Node& from, const Node& to) {
    const int32_t x = figure.is_car() ? kWheelsX : feet_x(), y = figure.is_car() ? kWheelsY : feet_y();
    figure.animations()->set_target(figure.animation(), to.x - x, to.y - y);
    figure.sequence() = figure.first_sequence() + int32_t(heading_to(from, to));
    figure.go_on();
}
void Map::end_path(Figure& figure) {
    figure.sequence() = 0;
    figure.path_position() = Figure::kNoPath;
}
void Map::end_way(Figure& figure) {
    leave_cells(figure);
    figure.stop();
    figure.path_position() = Figure::kNoPath;
    figure.awaited_cell() = figure.awaited_next_cell() = kNoCell;
    figure.waiting_side() = kNotWaiting;
}
bool Map::is_lost(Figure& figure) {
    constexpr int32_t kNear = 200;                          // some stand beside their node
    if (is_room() || !figure.node()) return false;
    AnimationSet& set = *figure.animations();
    if (!set.valid(figure.animation())) return false;
    const bool has_way = figure.path_position() != Figure::kNoPath;
    const Node* const from = has_way ? figure.path_node(0) : figure.node().get();
    const Node* const to = has_way ? figure.path_node(1) : from;
    if (!from || !to) return true;
    if (!has_way && figure.moves()) {
        const Sequence& steps = set.sequences()[set.animations()[figure.animation()].sequence];
        if (steps.step_x != 0 || steps.step_y != 0) return true;
    }
    int32_t x = 0, y = 0;
    set.position(figure.animation(), x, y);
    x += figure.is_car() ? kWheelsX : feet_x();
    y += figure.is_car() ? kWheelsY : feet_y();
    const auto is_between = [](int32_t at, int32_t a, int32_t b) { return at >= std::min(a, b) - kNear && at <= std::max(a, b) + kNear; };
    return !is_between(x, from->x, to->x) || !is_between(y, from->y, to->y);
}
void Map::move_figure(Figure& figure, uint32_t now) {
    if (figure.path_position() == Figure::kNoPath) {
        figure.animations()->advance(figure.animation(), map_ports().game_ms());
        return;
    }
    if (figure.waiting_side() != kNotWaiting && must_wait(figure)) return;
    for (;;) {
        if (figure.moves()) {
            bool arrived = false;
            if (!walk_on(figure, now, arrived) || !arrived) return;
            ++figure.path_position();
            figure.previous_node() = figure.node();
            figure.node() = figure.path_node(0);
            if (!figure.path_node(1)) {
                leave_cells(figure);
                figure.stop();
                end_path(figure);
                return;
            }
        }
        const Node* const from = figure.path_node(0);
        const Node* const to = figure.path_node(1);
        if (!from || !to) return;
        if (from->is_station() && to->is_station()) {
            ride_to_next_station(figure);
            if (!figure.path_node(1)) { end_path(figure); return; }
        }
        turn_to_next_node(figure, *figure.path_node(0), *figure.path_node(1));
    }
}

// ---- all of them ---------------------------------------------------------------------------------------------
void Map::move_figures() {
    if (!figures()) return;
    const uint32_t now = map_ports().game_ms();
    for (Figure* f = figures().get(); f; f = f->next().get()) move_figure(*f, now);
    if (cell_width() == kCityCell) move_planes();
}
void Map::move_planes() {
    AnimationSet& set = *library()->planes();
    for (int32_t company = 0; company < kCompanies; ++company) {
        const int32_t plane = library()->company_planes()[company];
        if (plane < 0 || plane >= set.capacity() || !set.animations()[plane].running) continue;
        AnimationSet::Position at{};
        set.advance(plane, map_ports().game_ms(), &at);
        const AnimationSet::FrameBox frame = set.frame_box(plane);
        int32_t left, top;
        set.frame_corner(plane, left, top);
        const int32_t x = whole(at.x), y = whole(at.y);
        // A plane has left when it is outside, but not yet on the side where it came from.
        const auto origin = PlaneOrigin(map_ports().plane_origins()[company]);
        if (origin < PlaneOrigin::Above || origin > PlaneOrigin::Left) continue;
        const bool gone = (origin != PlaneOrigin::Right && x > view_max_x() + map_ports().view_width()) ||
                          (origin != PlaneOrigin::Below && y > view_max_y() + map_ports().view_height()) ||
                          (origin != PlaneOrigin::Above && y < view_min_y() - frame.height - top) ||
                          (origin != PlaneOrigin::Left && x < view_min_x() - frame.width - left);
        if (!gone) continue;
        set.stop(plane);
        map_ports().plane_origins()[company] = int32_t(PlaneOrigin::None);
        AdCampaign* const campaign = game().company_or_none(company)->company_advertising();
        if (campaign && campaign->running()) game().played_city().start_plane(company);  // once more, as long as it goes on
    }
}
} // namespace pc2::sim
