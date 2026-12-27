// Gangsters, guards and policemen.
#include "sim/fights.h"
#include <cstdlib>
#include "sim/company.h"
#include "sim/goals.h"
#include "sim/host.h"
#include "sim/local_list.h"
#include "sim/missions.h"
#include "sim/people_internal.h"
#include "sim/rivals.h"

namespace pc2::sim {
namespace {
constexpr int kArmsLength = 60;

Company* company_of(Person& p) { return game().company_or_none(p.hired_by()); }
void count_crime(Person& boss_of) {
    if (Company* const c = company_of(boss_of)) ++game().player_of(*c).crimes();
}
void stand_still(Person& p) {
    if (p.figure()->path_position() == -1) p.stop_motion();
    else p.stop_walking();
}
// Weapons::Light when the company has none.
Weapon weapon_of(Person& p) {
    return p.is(Role::Policeman) ? p.weapon() : p.is(Role::Guard) ? Weapon(company_of(p)->guard_level()) : Weapon(company_of(p)->gangster_level());
}
int value_of_weapon(Person& p, Trait what) {
    if (!p.is(Role::Policeman)) return company_of(p)->trait(p.role(), what);
    // The original reads one row too far in the table of guards: heavily armed policemen strike like nobody else and never fall.
    constexpr int kPolice[3][3] = {{0, 30, 200}, {0, 40, 300}, {0, 20'000, 50'000}};
    return kPolice[int(p.weapon()) - 1][int(what)];
}
bool has_side(Person& p) { return p.is(Role::Policeman) || company_of(p); }

// ---- sight -----------------------------------------------------------------------------------------------------------
bool same_room(Person& a, Person& b) { return is_for_guests(a.cell()->state->ground.sprite) == is_for_guests(b.cell()->state->ground.sprite); }
bool in_front(int facing, int direction) {
    const int turn = (direction - facing) & 7;
    return turn <= 2 || turn >= 6;
}
// Motion -1 counts as direction 7: the original's table is read before its beginning, where another one ends.
bool sees(Person& p, Person& other) { return same_room(p, other) && in_front(p.motion() % 8, p.direction_to(other)); }
bool notices(Person& watchman, Person& suspect) {
    const bool police = watchman.is(Role::Policeman);
    if (!suspect.figure()) return false;
    if (suspect.job() == Job::Harass && (!police || watchman.job() == Job::RaidAll)) return suspect.is(State::Harassing);
    if (police || watchman.motion() != Person::kNoMotion) return sees(watchman, suspect);
    return same_room(watchman, suspect) && watchman.direction_to(suspect) == 0; // nothing useful lies before the first table
}
} // namespace

Weapon Person::weapon() {
    if (partner() < int(Weapon::Light) || partner() > int(Weapon::Heavy)) partner() = int(Weapon::Light);
    return Weapon(partner());
}
void Person::take_weapon() {
    Company* const c = game().company_or_none(hired_by());
    if (!is(Role::Policeman) && (hired_by() == -1 || !(is(Role::Guard) || is(Role::Gangster)))) return;
    const Weapon w = is(Role::Policeman) ? weapon() : is(Role::Guard) ? Weapon(c->guard_level()) : Weapon(c->gangster_level());
    if (w == Weapon::Light) set_gait(motion::kWalksWithPistol);
    else if (w == Weapon::Medium) set_gait(motion::kWalksWithRifle);
    else if (w == Weapon::Heavy) set_gait(motion::kWalksWithMachineGun);
}
void Person::give_up_job() {
    const bool policeman = is(Role::Policeman);
    if ((job() == Job::DemandProtectionMoney || job() == Job::CollectProtectionMoney) && pizzeria()) {
        Company* const own = game().company_or_none(hired_by());
        if (Company* const other = game().company_or_none(pizzeria()->company()); own && other) own->end_protection(other->number(), own->number(), false);
    }
    if (!policeman && hired_by() == -1) return;
    Building* const headquarters = policeman ? nullptr : game().company_or_none(hired_by())->headquarters().get();
    const auto report_back = [&] { if (!inside() && headquarters) go_to(*headquarters, Errand::Report); };
    switch (job()) {
    case Job::Harass: case Job::PlantBomb:
        if (!inside()) follow_plan();
        hired_by() = -1;
        break;
    case Job::ReleaseRats: case Job::BlowUpHeadquarters: case Job::ReleaseCockroaches: case Job::ReleaseWoodworms: case Job::PlantStinkBomb:
    case Job::PlantFireBomb:
        report_back();
        set_bubble(Bubble::None);
        break;
    case Job::Abduct:
        partner() = -1;
        report_back();
        break;
    case Job::SmashFurniture: case Job::BeatUp:
        victim() = -1;
        report_back();
        break;
    case Job::Fight: case Job::FrightenGuests: case Job::Protect: case Job::DemandProtectionMoney: case Job::CollectProtectionMoney: case Job::BlowUpWarehouse:
        report_back();
        break;
    case Job::RaidGangsters: case Job::RaidAll: case Job::RaidStockroom:
        if (!inside() && (policeman || headquarters)) go_to(need_home(), Errand::GoHome);
        break;
    default: break;
    }
    set_job(Job::None);
}

Node* place_beside(Person& p, int32_t other, int32_t& direction) {
    LocalList places;
    int32_t back[8];
    Person& o = *person(other);
    if (!o.figure()) return nullptr;
    Map& map = *p.map();
    Cell& centre = *o.cell();
    constexpr int kOpposite[8] = {2, 3, 0, 1, 6, 7, 4, 5};
    for (int d = 0; d < 8; ++d) {
        Cell* const t = map.neighbour(map.neighbour(&centre, Side(d)), Side(d));
        if (!t->state->walkable || t->state->node == -1) continue;
        places.add(t);
        back[places.count - 1] = kOpposite[d];
    }
    if (places.count <= 0) return nullptr;
    const int32_t i = int32_t(random().in_range(0, uint32_t(places.count - 1)));
    direction = back[i];
    return footpath(map, places.at<Cell>(i)->state->node);
}

// ---- pursuit -----------------------------------------------------------------------------------------------------------
namespace {
// Importance of a suspect. From kSkirmish on nobody is followed, a fight begins at once.
constexpr int kNobody = -1, kHarmless = 1, kBomber = 2, kCourier = 3, kThug = 4, kAbductor = 5, kGangster = 6;

int importance(Person& watchman, Person& v) {
    const bool waits = v.job() == Job::DemandProtectionMoney || v.job() == Job::CollectProtectionMoney;
    const bool raid_on_gangsters = watchman.is(Role::Policeman) && watchman.job() == Job::RaidGangsters;
    if (v.is_dead() || &v == &watchman || (waits && (!watchman.is(Role::Policeman) || v.is(Role::Gangster)))) return kNobody;
    if (v.job() == Job::None && (watchman.is(Role::Policeman) || !v.is(Role::Gangster))) return kNobody;
    int value = kNobody;
    switch (v.role()) {
    case Role::Punk: value = raid_on_gangsters ? kNobody : v.job() == Job::Harass ? kHarmless : kBomber; break;
    case Role::Courier: value = raid_on_gangsters ? kNobody : kCourier; break;
    case Role::Thug: value = kThug; break;
    case Role::Gangster: value = v.job() == Job::Abduct ? kAbductor : kGangster; break;
    default: break;
    }
    return value != kNobody && notices(watchman, v) ? value : kNobody;
}

// Whoever is not worth a fight gives up as soon as he is reached. True: this is settled, or he is gone.
bool catch_suspect(Person& p, int32_t id) {
    if (!p.figure()) return false;
    Person* const v = person(id);
    const bool gang = p.is(Role::Guard) || p.is(Role::Gangster), police = p.is(Role::Policeman);
    if (!v || !v->inside() || (gang && v->job() == Job::None) || v->is(State::Surrendered)) return true;
    if (!v->is_near(p, kArmsLength) || v->job() == Job::None) return false;
    if (v->hired_by() != -1 && v->is(Role::Courier)) {
        Company& c = *company_of(*v);
        if (v->job() == Job::PlantFireBomb) ++c.bombs_foiled();
        if (police) ++c.gangsters_arrested();
    }
    if (!police && v->is(Role::Courier)) count_crime(p);
    v->set_state(police ? State::Surrendered : State::Caught);
    v->goal() = v->motion() % 8;
    stand_still(*v);
    v->set_job(Job::None);
    return true;
}

enum class Confrontation { TooFar, GivesUp, Fights };
// Thugs count heads before they give up.
Confrontation confront(Person& p, Restaurant& r, int32_t id) {
    if (!p.figure()) return Confrontation::GivesUp;
    Person* const v = person(id);
    const bool gang = p.is(Role::Guard) || p.is(Role::Gangster), police = p.is(Role::Policeman);
    if (!v || !v->inside() || v->is_dead() || (gang && v->job() == Job::None) || v->is(State::Surrendered)) return Confrontation::GivesUp;
    if (!v->is_near(p, kArmsLength) || v->job() == Job::None) return Confrontation::TooFar;
    const int we = gang ? r.count_waiting_gangsters() + r.count_guards() : r.count_police();
    const int they = r.count_attackers();
    const bool gives_up = we != they ? we > they : random().in_range(1, 100) >= 50;
    stand_still(*v);
    if (!gives_up) {
        v->set_state(State::Fighting);
        v->target() = p.id();
        r.frighten_guests(Bubble::Frightened);
        return Confrontation::Fights;
    }
    if (police) {
        if (v->hired_by() != -1) ++company_of(*v)->gangsters_arrested();
        v->set_state(State::Surrendered);
    } else {
        count_crime(p);
        v->set_state(State::Caught);
    }
    v->goal() = p.direction_to(p); // the original asks for the direction to oneself, so it is always the same
    v->set_job(Job::None);
    return Confrontation::GivesUp;
}
bool follow(Person& p, int32_t& direction) {
    Node* const n = place_beside(p, p.target(), direction);
    if (p.walk_end() == n) return false;
    p.walk_to(n);
    return true;
}
} // namespace

bool watch(Person& p, Restaurant& r) {
    if (!r.building()) return false;
    const int before = p.alarm();
    int most = kNobody;
    int32_t suspect = 0;
    for (int i = 0; i < r.building()->visitors().count; ++i) {
        Person& v = *visitor(*r.building(), i);
        if (const int value = importance(p, v); value > most) { most = value; suspect = v.id(); }
    }

    if (most > before) {
        p.target() = suspect;
        p.alarm() = most;
        if (most < kAbductor) {
            int32_t direction = p.goal();
            Node* const n = place_beside(p, suspect, direction);
            if (p.walk_end() == n) return false;
            p.goal() = direction;
            p.set_state(State::Pursuing);
            p.walk_to(n);
            return true;
        }
        Person& v = *person(suspect);
        p.set_state(State::Fighting);
        v.target() = p.id();
        v.set_state(State::Fighting);
        r.frighten_guests(Bubble::Frightened);
        if (v.hired_by() != -1) ++company_of(v)->fights();
        return false;
    }
    if (before == kNobody) return false;
    Person* const v = person(p.target());
    if (!v || !v->figure() || v->is_dead()) {
        p.alarm() = kNobody;
        return false;
    }
    Confrontation result = Confrontation::Fights;
    if (before > 0 && before < kThug) result = catch_suspect(p, p.target()) ? Confrontation::GivesUp : Confrontation::TooFar;
    else if (before == kThug) result = confront(p, r, p.target());
    else return false;
    int32_t direction = 0;
    switch (result) {
    case Confrontation::TooFar: return follow(p, direction);
    case Confrontation::GivesUp:
        p.goal() = p.motion();
        p.stop_walking();
        p.alarm() = kNobody;
        p.set_state(State::GoingToWork);
        return false;
    case Confrontation::Fights:
        p.stop_walking();
        p.set_state(State::Fighting);
        return false;
    }
    return false;
}
bool meet_guards(Person& p, Restaurant& r) {
    if (!r.building()) return false;
    for (int i = 0; i < r.building()->visitors().count; ++i) {
        Person& v = *visitor(*r.building(), i);
        if (!(v.is(Role::Guard) || v.is(Role::Policeman)) || v.is_dead() || !sees(p, v)) continue;
        if (!p.is(State::Fighting) && p.hired_by() != -1) ++company_of(p)->fights();
        p.set_state(State::Fighting);
        p.target() = v.id();
        v.set_state(State::Fighting);
        v.target() = p.id();
        r.frighten_guests(Bubble::Frightened);
        return true;
    }
    return false;
}
void lead_away_prisoners(Person& policeman) {
    Building& b = *policeman.pizzeria();
    for (int i = 0; i < b.visitors().count; ++i) {
        Person& v = *visitor(b, i);
        if (!(v.is(Role::Punk) || v.is(Role::Thug) || v.is(Role::Courier)) || !v.is(State::Surrendered)) continue;
        v.set_state(State::LedAway);
        v.condition() = Condition::Arrested;
        v.home() = policeman.home();
    }
}

// ---- fights -------------------------------------------------------------------------------------------------------------
bool is_in_reach(Person& p, int32_t victim) {
    if (!p.figure()) return false;
    if (p.is(Role::Policeman) || p.is(Role::Guard) || p.is(Role::Gangster)) return true; // they shoot
    return p.is(Role::Thug) && p.is_near(*person(victim), kArmsLength);
}
int32_t strike_motion(Person& p, Person& victim) {
    const int direction = p.direction_to(victim);
    Restaurant& r = *game().restaurant_in(*p.pizzeria());
    const auto with = [&](Noise s, int32_t motion) { play(r, s); return motion + direction; };
    if (p.is(Role::Thug)) return with(Noise::HitByThug, motion::kThugStrikes);
    switch (weapon_of(p)) {
    case Weapon::Light: return with(Noise::HitLight, motion::kShootsPistol);
    case Weapon::Medium: return with(Noise::HitMedium, motion::kShootsRifle);
    case Weapon::Heavy: return with(Noise::HitHeavy, motion::kShootsMachineGun);
    }
    return Person::kNoMotion;
}
namespace {
void play_strike_outside(Person& p) {
    if (p.is(Role::Thug)) return window_ports().sound().play_once_more(int32_t(CitySound::HitByThug));
    switch (weapon_of(p)) {
    case Weapon::Light: return window_ports().sound().play_in_shown_city(int32_t(CitySound::HitLight));
    case Weapon::Medium: return window_ports().sound().play_in_shown_city(int32_t(CitySound::HitMedium));
    case Weapon::Heavy: return window_ports().sound().play_in_shown_city(int32_t(CitySound::HitHeavy));
    }
}
int32_t hurt_motion(Person& p, Person& by) {
    int32_t hurt = p.direction_to(by);
    if (p.is(Role::Thug)) {
        hurt += motion::kThugIsHit;
        p.start_motion(hurt);
    } else switch (weapon_of(p)) {
    case Weapon::Light: hurt += motion::kIsHitWithPistol; break;
    case Weapon::Medium: hurt += motion::kIsHitWithRifle; break;
    case Weapon::Heavy: hurt += motion::kIsHitWithMachineGun; break;
    }
    window_ports().sound().say_in_restaurant(game().restaurant_in(*p.pizzeria()), int32_t(p.role()), sentence::kOuch, true);
    return hurt;
}
bool hits(Person& p, Person& victim, bool outside) {
    if (!has_side(p)) return false;
    int chance; // percent
    if (p.is(Role::Thug)) {
        const int level = company_of(p)->thug_level();
        chance = level == 1 ? 40 : level == 2 ? 50 : level == 3 ? 60 : 100;
    } else {
        constexpr int kMoving[] = {30, 25, 50}, kStanding[] = {50, 85, 70};
        const bool moves = outside ? victim.condition() == Condition::Dodging : victim.figure()->path_position() != -1;
        chance = (moves ? kMoving : kStanding)[int(weapon_of(p)) - 1];
    }
    return int(random().in_range(1, 100)) <= chance;
}
void strike(Person& p, Person& victim) {
    if (victim.is_dead()) return;
    p.condition() = Condition::Striking;
    p.start_motion(strike_motion(p, victim));
}
void step_aside(Person& p) {
    if (!p.figure()) return;
    p.walk_to(p.map()->random_floor(false, false, false));
    constexpr int32_t kFewestSteps = 5, kMostSteps = 12;
    if (Node* const n = p.figure()->path().at(int32_t(random().in_range(kFewestSteps, kMostSteps)))) p.walk_to(n); // not the whole way
    p.condition() = Condition::Dodging;
}
void hurt(Person& p, Person& by, bool outside) {
    if (!has_side(p)) return;
    const int protection = value_of_weapon(p, Trait::Health);
    if (!has_side(by)) return;
    const int damage = value_of_weapon(by, Trait::Strength);
    const int loss = protection ? int(100.0 / protection * damage) : 100;
    if (p.health() <= loss) {
        p.health() = 0;
        return;
    }
    p.health() = std::max(p.health() - loss, 0);
    if (!outside) p.show_health();
}
void die(Person& p, Person* killer, bool outside) {
    if (killer && killer->is(Role::Guard))
        if (Company* const c = company_of(*killer)) {
            ++game().player_of(*c).crimes();
            game().rivals()->change_anger(c->player(), -5);
        }
    if (p.hired_by() != -1 && (p.is(Role::Gangster) || p.is(Role::Thug))) {
        if (Company* const c = company_of(p)) ++c->gangsters_lost();
        if (Company* const c = company_of(*killer)) ++c->kills();
    }
    City& city = game().played_city();
    ++city.people_killed();
    Node* at = nullptr;
    int direction = 0;
    if (!outside) {
        p.clear_bubble_picture();
        p.redraw();
        at = p.node();
        direction = p.direction_to(*killer);
    }
    if (!p.is(Role::Policeman)) company_of(p)->lose(p.id());
    if (!outside) {
        Restaurant* const r = game().restaurant_in(*p.pizzeria());
        p.remove_figure();
        p.set_state(State::Dying);
        p.create_figure(true, p.role(), Profession::Any); // for the dead there is another picture
        window_ports().sound().say_in_restaurant(r, int32_t(p.role()), sentence::kLastWords, true);
        play(*r, p.is(Role::Gangster) || p.is(Role::Thug) ? Noise::GangsterDies : Noise::Death);
    } else {
        p.set_state(State::Gone);
        game().people_left() = true;
        p.building()->leave(p, false);
    }
    if (p.is(Role::Policeman)) {
        PoliceSquad& raid = city.squads()[p.squad()];
        ++raid.killed;
        if (raid.killed == raid.officers) city.end_raid(RaidResult::AllKilled, p.squad());
        else if (raid.killed + raid.returned == raid.officers) city.end_raid(RaidResult::Over, p.squad());
    }
    if (!outside) {
        p.place_at(at);
        p.counter() = p.position().y;
        p.start_motion(direction);
    }
    if (game().shown_person().get() == &p && tell_window(game().main_window(), kShowFirstPage2)) {
        game().shown_person() = nullptr;
        game().person_was_chosen() = true;
    }
}

// Somebody of the other side who is still able to fight.
Person* pick_opponent(Person& p) {
    LocalList opponents;
    Building& b = *p.building();
    for (int i = 0; i < b.visitors().count; ++i) {
        Person& v = *visitor(b, i);
        if (!v.is_fighter() || v.is_dead() || !v.figure()) continue;
        if ((p.is(State::DefenceOutside) && v.is(State::AmbushOutside)) || (p.is(State::AmbushOutside) && v.is(State::DefenceOutside))) opponents.add(&v);
    }
    if (opponents.count < 1) return nullptr;
    Person* const v = opponents.at<Person>(int32_t(random().in_range(0, uint32_t(opponents.count - 1))));
    p.target() = v->id();
    return v;
}
void end_fight_outside(Person& p) {
    p.set_job(Job::None);
    if (p.is(State::DefenceOutside)) return p.wait_or_leave();
    if (!p.is(State::AmbushOutside)) return;
    if (p.hired_by() == game().own_player_company()) game().missions().check(Mission::AttackHeadquarters);
    // The couriers of the beaten side disappear too. Everyone who leaves the list moves the others up, so every second one stays.
    for (int i = 0; i < p.building()->visitors().count; ++i) {
        Person& v = *visitor(*p.building(), i);
        if (!v.is(Role::Courier)) continue;
        v.set_state(State::Gone);
        game().people_left() = true;
        company_of(v)->lose(v.id());
        p.building()->leave(v, false);
    }
    if (Company* const c = company_of(p)) {
        p.settle_in(*c->headquarters());
        p.wait_or_leave();
    }
}
} // namespace

void fight_outside(Person& p) {
    switch (p.condition()) {
    case Condition::WasHit: case Condition::Dodging: // one step lost
        p.condition() = Condition::None;
        return;
    case Condition::Striking: break;
    default:
        if (!pick_opponent(p)) return end_fight_outside(p);
        p.condition() = Condition::Striking;
        return play_strike_outside(p);
    }
    p.condition() = Condition::None;
    Person* const v = person(p.target());
    if (!v || v->is_dead()) {
        p.target() = -1;
        return;
    }
    if (hits(p, *v, true)) {
        v->condition() = Condition::WasHit;
        hurt(*v, p, true);
        if (v->health() < 1) die(*v, &p, true);
        else if (!p.is(Role::Thug)) p.condition() = Condition::Dodging;
    } else if (!p.is(Role::Thug) && random().in_range(1, 100) < 50) p.condition() = Condition::Dodging;
}

void fight(Person& p, Restaurant&) {
    if (!p.is(Role::Policeman) && p.hired_by() == -1) return;
    const int32_t opponent = p.target();
    Person* const v = person(opponent);
    if (!v || v->is_dead() || !v->inside() || (!v->is(Role::Policeman) && v->hired_by() == -1)) return p.set_state(State::FightOver);
    const bool in_reach = is_in_reach(p, opponent);
    const bool walks = p.figure()->path_position() != -1;
    const bool strikes = p.is_moving() && !walks;

    switch (p.condition()) {
    case Condition::WasHit:
        if (!strikes) p.condition() = Condition::None;
        return;
    case Condition::Dodging:
        if (!walks) p.condition() = Condition::None;
        return;
    case Condition::Striking: break;
    default: {
        if (!in_reach) {
            int32_t direction = p.goal();
            Node* const n = place_beside(p, opponent, direction);
            p.goal() = direction;
            p.walk_to(n);
            return;
        }
        if (walks) return p.stop_walking();
        if (strikes) p.stop_motion();
        return strike(p, *v);
    }
    }
    if (strikes) return;
    if (!hits(p, *v, false)) {
        if (p.is(Role::Thug)) p.condition() = Condition::None;
        else if (random().in_range(1, 100) < 50) strike(p, *v);
        else {
            p.condition() = Condition::None;
            step_aside(p);
        }
        return;
    }
    v->condition() = Condition::WasHit;
    const int32_t motion = hurt_motion(*v, p);
    v->stop_motion();
    v->start_motion(motion);
    hurt(*v, p, false);
    if (v->health() > 0) {
        if (v->is(State::AtExit)) v->set_state(State::Fighting);
        p.condition() = Condition::None;
        if (!p.is(Role::Thug)) step_aside(p);
    } else if (v->is_dead()) p.set_state(State::FightOver);
    else {
        p.goal() = p.direction_to(*v);
        p.set_state(State::FightOver);
        die(*v, &p, false);
    }
}

// ---- abduction ------------------------------------------------------------------------------------------------------------
bool abduction_is_pointless(Person& p, Restaurant& r) {
    Person* const v = person(p.partner());
    Employee* const e = v ? game().staff().at<Employee>(v->employee()) : nullptr;
    return !e || e->company() == -1 || e->restaurant() == -1 || game().restaurant(e->company(), e->restaurant()) != &r;
}
bool is_being_abducted(Person& employee) {
    List& people = game().people();
    for (int i = 0; i < people.count; ++i)
        if (Person& p = *people.at<Person>(i); p.is(Role::Gangster) && p.partner() == employee.id()) return true;
    return false;
}
bool abduct(Person& p, Restaurant& r) {
    if (!p.figure()) return false;
    const int32_t employee = p.partner();
    const auto row = [&](Point at) { return cell_under(*p.map(), at)->state->number / p.map()->columns(); };
    for (int i = 0; i < r.building()->visitors().count; ++i) {
        Person& v = *visitor(*r.building(), i);
        if (v.id() != employee) continue;
        const Point there = v.position();
        // Only the rows of tiles are compared, however far away he is along the row.
        if (std::abs(row({there.x + p.map()->feet_x(), there.y + p.map()->feet_y()}) - row(p.map_position())) >= 5) continue;
        if (p.hired_by() == game().own_player_company()) game().missions().check(Mission::AbductCook, v.id());
        v.set_state(State::Abducted);
        v.condition() = Condition::Abducted;
        game().rivals()->replace_victim(r, v);
        v.partner() = p.id();
        return true;
    }
    return false;
}
} // namespace pc2::sim
