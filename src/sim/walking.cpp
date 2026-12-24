// How people get from one place to another, and what they do when they reach a building.
#include "sim/host.h"
#include "sim/local_list.h"
#include "sim/people_ports.h"

namespace pc2::sim {
// ---- on the map ----------------------------------------------------------------------------------------------------
bool Person::move(Node* from, Node* to) {
    if (!sprite()) return false;
    auto& ports = people_ports();
    const bool on_the_way = ports.start_way(*map(), *sprite(), from, to);
    ports.advance(*map(), *sprite(), ports.game_ms());
    return on_the_way;
}
// The step to the next node is finished first; from there a new way begins.
bool Person::turn_to(Node* to) {
    auto& ports = people_ports();
    Sprite& found = *static_cast<Sprite*>(host().allocate(Sprite::kBytes));
    ports.create_path(found);
    Sprite& s = *sprite();
    Node* const behind = s.path().at(s.path_position());
    Node* const ahead = s.path().at(s.path_position() + 1);
    const bool ok = ports.find_way(*map(), ahead, to, found);
    s.path().count = 0;
    ports.append_to_path(s, behind);
    ports.append_to_path(s, ahead);
    for (int i = 1; Node* const n = found.path().at(i); ++i) ports.append_to_path(s, n);
    s.path_position() = 0;
    ports.destroy_path(found);
    host().release(&found);
    ports.advance(*map(), s, ports.game_ms());
    return ok;
}
void Person::stop_walking() {
    Sprite& s = *sprite();
    if (s.path_position() < 0) return;
    auto& ports = people_ports();
    Node* const behind = s.path().at(s.path_position());
    Node* const ahead = s.path().at(s.path_position() + 1);
    const Locked lock(*game().figures_lock());
    s.path().count = 0;
    ports.append_to_path(s, behind);
    ports.append_to_path(s, ahead);
    s.path_position() = 0;
    ports.advance(*map(), s, ports.game_ms());
}
bool Person::walk_to(Node* to) {
    if (!sprite()) return false;
    const Locked lock(*game().figures_lock());
    Node* const from = node();
    return is_moving() && sprite()->path_position() != -1 ? turn_to(to) : move(from, to);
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
Node* Person::walk_end() { return sprite() ? sprite()->path().at(sprite()->path().count - 1) : nullptr; }

// Up to 28 tiles to the left; for guests who found no place and look around before they go.
Node* Person::way_out_of_queue() {
    auto& ports = people_ports();
    constexpr int kLeft = 2;
    Tile* at = map()->tile(node()->tile());
    const int steps = int(random().in_range(16, 28));
    for (int i = 0; i < steps; ++i) {
        Tile* const next = ports.neighbour(*map(), *at, kLeft);
        if (!next || !next->info || !next->info->walkable()) break;
        at = next;
    }
    return map()->node(at->info->node());
}

// Something was put into the restaurant: a new way to the same place if it stands on the old one.
void Person::avoid_obstacles() {
    if (!sprite()) return;
    const Locked lock(*game().figures_lock());
    if (!is_moving() || sprite()->path_position() == -1) return;
    auto& path = sprite()->path();
    for (int i = sprite()->path_position(); Node* const n = path.at(i); ++i)
        if (!map()->tile(n->tile())->info->walkable()) {
            turn_to(walk_end());
            return;
        }
}
// Would he be unable to finish his walk if something stood on these tiles?
bool Person::loses_way(List& tiles) {
    if (!sprite() || !is_moving() || sprite()->path_position() == -1) return false;
    auto& ports = people_ports();
    Node* const end = walk_end();
    for (int i = 0; i < tiles.count; ++i)
        if (map()->node(tiles.at<Tile>(i)->info->node()) == end) return true;
    ports.mark_walkable_nodes(*map());
    ports.block_tiles(*map(), tiles, true);
    const bool lost = !ports.is_reachable(*map(), node(), end);
    ports.block_tiles(*map(), tiles, false);
    ports.unmark_nodes(*map());
    return lost;
}
// Would he be locked in, now or at the end of his walk? Says no for somebody who neither walks nor plays a motion.
bool Person::loses_exit(List& tiles) {
    if (!sprite() || !is_moving()) return false;
    auto& ports = people_ports();
    Node* const exit = ports.exit(*map());
    ports.block_tiles(*map(), tiles, true);
    bool lost = !ports.is_reachable(*map(), node(), exit);
    if (sprite()->path_position() != -1)
        if (Node* const end = walk_end(); end != exit) lost |= !ports.is_reachable(*map(), end, exit);
    ports.block_tiles(*map(), tiles, false);
    return lost;
}

// In front of a building, between its doors.
void Person::walk_to_aim() { move(node(), people_ports().arrival_node(*aim())); }
// A few nodes away from the home, never straight back.
void Person::walk_about() {
    Map& city = *game().city().map();
    const Locked lock(*game().figures_lock());
    LocalList choices;
    Node* at = city.node(home()->node());
    Node* before = at;
    constexpr int kSteps = 2;
    for (int i = 0; i < kSteps; ++i) {
        choices.clear();
        for (int k = 0; k < Node::kNeighbours; ++k)
            if (at->neighbour(k) != -1)
                if (Node* const n = city.node(at->neighbour(k)); n != before) choices.add(n);
        if (choices.count < 1) break;
        before = at;
        at = choices.at<Node>(int32_t(random().in_range(0, uint32_t(choices.count - 1))));
    }
    move(node(), at);
}
void Person::stroll() {
    Node* const from = node();
    Node* const to = people_ports().random_neighbour(*map(), from, sprite() ? sprite()->next_node().get() : nullptr);
    if (is_moving()) turn_to(to);
    else move(from, to);
}

// ---- between buildings -------------------------------------------------------------------------------------------------
void Person::hide_in(Building* b) {
    if (hidden()) return;
    hidden() = true;
    if (b) people_ports().enter_list(*b, *this);
    if (map()) sprite()->flags() |= Sprite::kHidden;
}
void Person::come_out_of(Building* b) {
    if (!hidden()) return;
    if (b) people_ports().leave_list(*b, *this, false);
    hidden() = false;
    building() = nullptr;
    if (sprite()) sprite()->flags() &= uint8_t(~Sprite::kHidden);
}
void Person::go_to(Building& to, Errand e) {
    if (is(Role::Explosion)) return;
    const Locked lock(*game().figures_lock());
    Node* const door = map()->node(to.node());
    errand() = e;
    destination() = door;
    if (building()) come_out_of(building().get());
    building() = &to;
    if (to.type() == BuildingType::Pizzeria) pizzeria() = &to;
    else if (!has_plan()) wait_or_leave();
    else set_state(State::Travelling);
    if (is_fighter()) wait_or_leave();
    walk_to(door);
}
void Person::appear_at(Building& b, bool list_him) {
    auto& ports = people_ports();
    if (building()) ports.leave_list(*building(), *this, false);
    Map& city = *game().city().map();
    building() = &b;
    if (list_him) ports.enter_list(b, *this);
    place_at(city.node(b.node()));
}
void Person::settle_in(Building& b) {
    for (int zone = 0; zone < kTimeZones; ++zone) plan(zone) = &b;
    home() = &b;
    go_to(b, Errand::Report);
}
void Person::move_home(int building_type, Building* b) {
    if (!b) b = people_ports().random_building(game().city(), BuildingType(building_type));
    home() = b;
    for (int zone = 0; zone < kTimeZones; ++zone) plan(zone) = b;
}
void Person::follow_plan() {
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
        const int percent = kStays[game().time_zone()];
        return int(random().in_range(1, 100)) <= percent ? State::AtBuilding : State::LeavingBuilding;
    };
    switch (role()) {
    case Role::Official: case Role::FatMan: case Role::Celebrity: case Role::Cook: case Role::Manager: case Role::Waiter: case Role::ErrandBoy:
    case Role::Mayor: case Role::CelebrityGuest: case Role::Resident:
        return set_state(State::AtBuilding);
    case Role::Policeman: case Role::JobSeeker: case Role::Punk:
        return set_state(State::LeavingBuilding);
    case Role::Guard: case Role::Gangster: case Role::Thug: case Role::Courier:
        if (home()->type() == BuildingType::Jail) set_state(State::LeavingBuilding);
        else if (home()->type() == BuildingType::Headquarters) set_state(State::AtBuilding);
        return;
    default: return set_state(dice());
    }
}

// ---- hungry people in the street ---------------------------------------------------------------------------------------
namespace {
bool likes(Person& p, Restaurant& r) { return !r.closed() && people_ports().attraction(r, p.group()) >= p.demands(); }
} // namespace
void Person::look_for_pizzeria() {
    auto& ports = people_ports();
    const Point p = position();
    List& near = *ports.pizzerias_near(*game().cities().at<City>(city()), group(), {p.x + kFeet.x, p.y + kFeet.y});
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
        if (b.type() == BuildingType::Pizzeria)
            if (Restaurant* const r = game().restaurant_in(b); r && likes(*this, *r)) visit(b);
    } else if (n > 1) { // he changes his mind for another company only
        Building& b = *ports.favourite(*this, near);
        if (likes(*this, *game().restaurant_in(b)) && (!found() || pizzeria()->company() != b.company())) visit(b);
    }
    ports.delete_list(&near);
}
} // namespace pc2::sim
