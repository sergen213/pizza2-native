// How people get from one place to another, and what they do when they reach a building.
#include "sim/host.h"
#include "sim/local_list.h"
#include "sim/people_internal.h"

namespace pc2::sim {
namespace {
bool is_reachable(Map& m, const Node& from, const Node& to) {
    uint16_t way[Map::kLongestPath];            // without room for it there is another answer for a way that ends where it begins
    return m.distance(from, to, way) != 0;
}
} // namespace

// ---- on the map ----------------------------------------------------------------------------------------------------
bool Person::move(Node* from, Node* to) {
    if (!figure()) return false;
    const bool on_the_way = map()->plan_path(Graph::Footpaths, *figure(), *from, *to);
    map()->move_figure(*figure(), map_ports().game_ms());
    return on_the_way;
}
// The step to the next node is finished first; from there a new way begins.
bool Person::turn_to(Node* to) {
    Figure& found = *static_cast<Figure*>(host().allocate(Figure::kBytes));
    found.path().create();
    Figure& s = *figure();
    Node* const behind = s.path().at(s.path_position());
    Node* const ahead = s.path().at(s.path_position() + 1);
    const bool ok = map()->find_path(*ahead, *to, found, Graph::Footpaths);
    s.path().count = 0;
    s.path().add(behind);
    s.path().add(ahead);
    for (int i = 1; Node* const n = found.path().at(i); ++i) s.path().add(n);
    s.path_position() = 0;
    found.path().destroy();
    host().release(&found);
    map()->move_figure(s, map_ports().game_ms());
    return ok;
}
void Person::stop_walking() {
    const Locked lock(game().figures_lock());           // the original has it only from the changes on, when the figure can already be a node further
    if (!figure()) return;                                  // he has left the game, but not yet every list; the original crashes
    Figure& s = *figure();
    if (s.path_position() < 0) return;
    Node* const behind = s.path().at(s.path_position());
    Node* const ahead = s.path().at(s.path_position() + 1);
    s.path().count = 0;
    s.path().add(behind);
    s.path().add(ahead);
    s.path_position() = 0;
    map()->move_figure(s, map_ports().game_ms());
}
bool Person::walk_to(Node* to) {
    if (!figure()) return false;
    const Locked lock(game().figures_lock());
    Node* const from = node();
    return is_moving() && figure()->path_position() != -1 ? turn_to(to) : move(from, to);
}
bool Person::start_work_at(Node* to) {
    if (!walk_to(to)) {
        set_state(State::GoingToExit);
        sent_away() = true;
        leave_if_told();
        return false;
    }
    set_state(State::GoingToWork);
    return true;
}
Node* Person::walk_end() { return figure() ? figure()->path().at(figure()->path().count - 1) : nullptr; }

// Up to 28 tiles to the left; for guests who found no place and look around before they go.
Node* Person::way_out_of_queue() {
    constexpr Side kLeft = Side::PreviousRow;
    Cell* at = map()->cell(node()->cell);
    const int steps = int(random().in_range(16, 28));
    for (int i = 0; i < steps; ++i) {
        Cell* const next = map()->neighbour(at, kLeft);
        if (!next || !next->state || !next->state->walkable) break;
        at = next;
    }
    return footpath(*map(), at->state->node);
}

// Something was put into the restaurant: a new way to the same place if it stands on the old one.
void Person::avoid_obstacles() {
    if (!figure()) return;
    const Locked lock(game().figures_lock());
    if (!is_moving() || figure()->path_position() == -1) return;
    auto& path = figure()->path();
    for (int i = figure()->path_position(); Node* const n = path.at(i); ++i)
        if (!map()->cell(n->cell)->state->walkable) {
            turn_to(walk_end());
            return;
        }
}
// Would he be unable to finish his walk if something stood on these tiles?
bool Person::loses_way(List& tiles) {
    if (!figure() || !is_moving() || figure()->path_position() == -1) return false;
    Node* const end = walk_end();
    for (int i = 0; i < tiles.count; ++i)
        if (footpath(*map(), tiles.at<Cell>(i)->state->node) == end) return true;
    map()->close_isolated_nodes();
    map()->block(tiles);
    const bool lost = !is_reachable(*map(), *node(), *end);
    map()->unblock(tiles);
    map()->open_nodes(Graph::Footpaths);
    return lost;
}
// Would he be locked in, now or at the end of his walk? Says no for somebody who neither walks nor plays a motion.
bool Person::loses_exit(List& tiles) {
    if (!figure() || !is_moving()) return false;
    Node* const exit = map()->random_exit();
    map()->block(tiles);
    bool lost = !is_reachable(*map(), *node(), *exit);
    if (figure()->path_position() != -1)
        if (Node* const end = walk_end(); end != exit) lost |= !is_reachable(*map(), *end, *exit);
    map()->unblock(tiles);
    return lost;
}

// In front of a building, between its doors.
void Person::walk_to_aim() { move(node(), aim()->any_door()); }
// A few nodes away from the home, never straight back.
void Person::walk_about() {
    Map& city = *game().played_city().map();
    const Locked lock(game().figures_lock());
    LocalList choices;
    Node* at = footpath(city, need_home().door());
    Node* before = at;
    constexpr int kSteps = 2;
    for (int i = 0; i < kSteps; ++i) {
        choices.clear();
        for (int k = 0; k < Node::kLinks; ++k)
            if (at->links[k] != -1)
                if (Node* const n = footpath(city, at->links[k]); n != before) choices.add(n);
        if (choices.count < 1) break;
        before = at;
        at = choices.at<Node>(int32_t(random().in_range(0, uint32_t(choices.count - 1))));
    }
    move(node(), at);
}
void Person::find_back() {
    if (!figure() || !map() || !map()->is_lost(*figure())) return;
    const Locked lock(game().figures_lock());
    map()->end_way(*figure());
    place_at(figure()->node().get());
    if (destination() && errand() != Errand::None) walk_to(destination().get());    // otherwise his next step decides
}
void Person::stroll() {
    Node* const from = node();
    Node* const to = map()->random_plain_node(Graph::Footpaths);
    if (is_moving()) turn_to(to);
    else move(from, to);
}

// ---- between buildings -------------------------------------------------------------------------------------------------
void Person::hide_in(Building* b) {
    if (hidden()) return;
    hidden() = true;
    if (b) b->enter(*this);
    if (map()) figure()->flags() |= Figure::kHidden;
}
void Person::come_out_of(Building* b) {
    if (!hidden()) return;
    if (b) b->leave(*this, false);
    hidden() = false;
    building() = nullptr;
    if (figure()) figure()->flags() &= uint8_t(~Figure::kHidden);
}
void Person::go_to(Building& to, Errand e) {
    if (is(Role::Explosion)) return;
    const Locked lock(game().figures_lock());
    Node* const door = footpath(*map(), to.door());
    errand() = e;
    destination() = door;
    if (building()) come_out_of(building().get());
    building() = &to;
    if (to.type() == BuildingType::Restaurant) pizzeria() = &to;
    else if (!has_plan()) wait_or_leave();
    else set_state(State::Travelling);
    if (is_fighter()) wait_or_leave();
    walk_to(door);
}
void Person::appear_at(Building& b, bool list_him) {
    if (building()) building()->leave(*this, false);
    Map& city = *game().played_city().map();
    building() = &b;
    if (list_him) b.enter(*this);
    place_at(footpath(city, b.door()));
}
void Person::settle_in(Building& b) {
    for (int zone = 0; zone < kTimeZones; ++zone) plan(zone) = &b;
    home() = &b;
    go_to(b, Errand::Report);
}
void Person::move_home(int building_type, Building* b) {
    if (!b) b = game().played_city().random_building(BuildingType(building_type), nullptr, false);
    home() = b;
    for (int zone = 0; zone < kTimeZones; ++zone) plan(zone) = b;
}
Building& Person::need_home() {
    if (!home()) move_home(int(BuildingType::Residence), nullptr);
    return *home();
}
void Person::follow_plan() {
    if (!plan(time_zone())) move_home(int(BuildingType::Residence), &need_home());
    set_state(State::Travelling);
    aim() = has_plan() ? plan(time_zone()) : home();
    go_to(*plan(time_zone()), Errand::FollowPlan);
}
bool Person::check_plan(int zone) {
    if (is(State::WaitingForCourier) || condition() == Condition::OnHoliday || zone == time_zone()) return false;
    Building* const next = plan(zone).get();
    const bool elsewhere = next != plan(time_zone()).get();
    if (elsewhere) {
        aim() = next;
        go_to(*next, Errand::FollowPlan);
        set_state(State::Travelling);
    }
    time_zone() = zone;
    return elsewhere;
}
int Person::planned_stays(Building& b) {
    int n = 0;
    for (int zone = 0; zone < kTimeZones; ++zone) n += plan(zone).get() == &b;
    return n;
}

// Who has arrived at a building stays in it or, depending on the time of the day, walks about in front of it.
void Person::wait_or_leave() {
    const auto dice = [&] {
        if (aim() && (aim()->type() == BuildingType::Pavilion || aim()->type() == BuildingType::Playground)) return State::LeavingBuilding;
        constexpr int kStays[kTimeZones] = {90, 90, 60, 20, 40, 20, 60, 70}; // percent
        const int percent = kStays[game().three_hours()];
        return int(random().in_range(1, 100)) <= percent ? State::AtBuilding : State::LeavingBuilding;
    };
    switch (role()) {
    case Role::Official: case Role::FatMan: case Role::Celebrity: case Role::Cook: case Role::Manager: case Role::Waiter: case Role::ErrandBoy:
    case Role::Mayor: case Role::CelebrityGuest: case Role::Resident:
        return set_state(State::AtBuilding);
    case Role::Policeman: case Role::JobSeeker: case Role::Punk:
        return set_state(State::LeavingBuilding);
    case Role::Guard: case Role::Gangster: case Role::Thug: case Role::Courier:
        if (need_home().type() == BuildingType::Jail) set_state(State::LeavingBuilding);
        else if (home()->type() == BuildingType::Headquarters) set_state(State::AtBuilding);
        return;
    default: return set_state(dice());
    }
}

// ---- hungry people in the street ---------------------------------------------------------------------------------------
namespace {
bool likes(Person& p, Restaurant& r) { return !r.pending_change() && r.rating(p.guest_group(), false) >= p.expected_rating(); }
} // namespace
void Person::look_for_pizzeria() {
    const Point p = position();
    List& near = *game().cities().at<City>(city())->advertised_restaurants(guest_group(), p.x + kFeet.x, p.y + kFeet.y);
    const int n = near.count;
    for (int i = 0; i < n; ++i) {
        const uint32_t b = near.find(i);
        if (seen().id_of(b) == -1) seen().add(b);
    }
    const auto visit = [&](Building& b) {
        if (regular_of() != -1 && regular_of() != b.company()) return;
        found() = true;
        pizzeria() = &b;
        go_to(b, Errand::Visit);
    };
    if (n == 1 && !found()) {
        Building& b = *near.at<Building>(0);
        if (b.type() == BuildingType::Restaurant)
            if (Restaurant* const r = game().restaurant_in(b); r && likes(*this, *r)) visit(b);
    } else if (n > 1) { // he changes his mind for another company only
        Building& b = *favourite_of(*this, near);
        if (likes(*this, *game().restaurant_in(b)) && (!found() || pizzeria()->company() != b.company())) visit(b);
    }
    delete_list(&near);
}
} // namespace pc2::sim
