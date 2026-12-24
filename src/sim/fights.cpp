// Gangsters, guards and policemen.
#include "sim/fights.h"
#include <cstdlib>
#include "sim/host.h"
#include "sim/local_list.h"
#include "sim/people_ports.h"

namespace pc2::sim {
namespace {
constexpr int kArmsLength = 60;
enum { kSmashing = 0, kDamage = 1, kProtection = 2 };           // columns of the table of weapons

Company* company_of(Person& p) { return game().company_or_none(p.company()); }
void count_crime(Person& boss_of) {
    if (Company* const c = company_of(boss_of)) ++game().player_of(*c).crimes();
}
void stand_still(Person& p) {
    if (p.figure()->path_position() == -1) p.stop_motion();
    else p.stop_walking();
}
// Weapons::Light when the company has none.
Weapon weapon_of(Person& p) {
    return p.is(Role::Policeman) ? p.weapon() : p.is(Role::Guard) ? company_of(p)->guard_weapon() : company_of(p)->gangster_weapon();
}
int value_of_weapon(Person& p, int what) {
    if (!p.is(Role::Policeman)) return people_ports().weapon_value(*company_of(p), p.role(), what);
    // The original reads one row too far in the table of guards: heavily armed policemen strike like nobody else and never fall.
    constexpr int kPolice[3][3] = {{0, 30, 200}, {0, 40, 300}, {0, 20'000, 50'000}};
    return kPolice[int(p.weapon()) - 1][what];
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
    Company* const c = game().company_or_none(company());
    if (!is(Role::Policeman) && (company() == -1 || !(is(Role::Guard) || is(Role::Gangster)))) return;
    const Weapon w = is(Role::Policeman) ? weapon() : is(Role::Guard) ? c->guard_weapon() : c->gangster_weapon();
    if (w == Weapon::Light) set_gait(0);
    else if (w == Weapon::Medium) set_gait(0x10);
    else if (w == Weapon::Heavy) set_gait(8);
}
void Person::give_up_job() {
    const bool policeman = is(Role::Policeman);
    if ((job() == Job::WaitForGang || job() == Job::WaitForAnybody) && pizzeria()) {
        Company* const own = game().company_or_none(company());
        if (Company* const other = game().company_or_none(pizzeria()->company()); own && other) people_ports().clear_grudge(*own, other->number(), own->number());
    }
    if (!policeman && company() == -1) return;
    Building* const headquarters = policeman ? nullptr : game().company_or_none(company())->headquarters().get();
    const auto report_back = [&] { if (!inside() && headquarters) go_to(*headquarters, Errand::Report); };
    switch (job()) {
    case Job::Harass: case Job::PlantBomb:
        if (!inside()) follow_plan();
        company() = -1;
        break;
    case Job::ReleaseRats: case Job::BlowUpHeadquarters: case Job::ReleaseCockroaches: case Job::ReleaseWoodworms: case Job::PlantStinkBomb: case Job::PlantFireBomb:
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
    case Job::Fight: case Job::FrightenGuests: case Job::Protect: case Job::WaitForGang: case Job::WaitForAnybody: case Job::BlowUpWarehouse:
        report_back();
        break;
    case Job::RaidGangsters: case Job::RaidAll: case Job::RaidStockroom:
        if (!inside() && (policeman || headquarters)) go_to(*home(), Errand::GoHome);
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
    const bool waits = v.job() == Job::WaitForGang || v.job() == Job::WaitForAnybody;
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
    if (v->company() != -1 && v->is(Role::Courier)) {
        Company& c = *company_of(*v);
        if (v->job() == Job::PlantFireBomb) ++c.attacks_foiled();
        if (police) ++c.gangsters_arrested();
    }
    if (!police && v->is(Role::Courier)) count_crime(p);
    v->set_state(police ? State::Surrendered : State::Caught);
    v->place() = v->motion() % 8;
    stand_still(*v);
    v->set_job(Job::None);
    return true;
}

enum class Confrontation { TooFar, GivesUp, Fights };
// Thugs count heads before they give up.
Confrontation confront(Person& p, Restaurant& r, int32_t id) {
    auto& ports = people_ports();
    if (!p.figure()) return Confrontation::GivesUp;
    Person* const v = person(id);
    const bool gang = p.is(Role::Guard) || p.is(Role::Gangster), police = p.is(Role::Policeman);
    if (!v || !v->inside() || v->is_dead() || (gang && v->job() == Job::None) || v->is(State::Surrendered)) return Confrontation::GivesUp;
    if (!v->is_near(p, kArmsLength) || v->job() == Job::None) return Confrontation::TooFar;
    const int we = gang ? ports.count_waiting_gangsters(r) + ports.count_guards(r) : ports.count_policemen(r);
    const int they = ports.count_attackers(r);
    const bool gives_up = we != they ? we > they : random().in_range(1, 100) >= 50;
    stand_still(*v);
    if (!gives_up) {
        v->set_state(State::Fighting);
        v->target() = p.id();
        ports.frighten_guests(r, Bubble::Frightened);
        return Confrontation::Fights;
    }
    if (police) {
        if (v->company() != -1) ++company_of(*v)->gangsters_arrested();
        v->set_state(State::Surrendered);
    } else {
        count_crime(p);
        v->set_state(State::Caught);
    }
    v->place() = p.direction_to(p); // the original asks for the direction to oneself, so it is always the same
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
            int32_t direction = p.place();
            Node* const n = place_beside(p, suspect, direction);
            if (p.walk_end() == n) return false;
            p.place() = direction;
            p.set_state(State::Pursuing);
            p.walk_to(n);
            return true;
        }
        Person& v = *person(suspect);
        p.set_state(State::Fighting);
        v.target() = p.id();
        v.set_state(State::Fighting);
        people_ports().frighten_guests(r, Bubble::Frightened);
        if (v.company() != -1) ++company_of(v)->fights();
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
        p.place() = p.motion();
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
        if (!p.is(State::Fighting) && p.company() != -1) ++company_of(p)->fights();
        p.set_state(State::Fighting);
        p.target() = v.id();
        v.set_state(State::Fighting);
        v.target() = p.id();
        people_ports().frighten_guests(r, Bubble::Frightened);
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
    auto& ports = people_ports();
    const int direction = p.direction_to(victim);
    Restaurant& r = *game().restaurant_in(*p.pizzeria());
    const auto with = [&](Sound s, int32_t motion) { ports.play(r, s); return motion + direction; };
    if (p.is(Role::Thug)) return with(Sound::HitByThug, 0x10);
    switch (weapon_of(p)) {
    case Weapon::Light: return with(Sound::HitLight, 0x30);
    case Weapon::Medium: return with(Sound::HitMedium, 0x40);
    case Weapon::Heavy: return with(Sound::HitHeavy, 0x38);
    }
    return Person::kNoMotion;
}
namespace {
void play_strike_outside(Person& p) {
    auto& ports = people_ports();
    if (p.is(Role::Thug)) return ports.play(CitySound::HitByThug, false);
    switch (weapon_of(p)) {
    case Weapon::Light: return ports.play(CitySound::HitLight, true);
    case Weapon::Medium: return ports.play(CitySound::HitMedium, true);
    case Weapon::Heavy: return ports.play(CitySound::HitHeavy, true);
    }
}
int32_t hurt_motion(Person& p, Person& by) {
    int32_t motion = p.direction_to(by);
    if (p.is(Role::Thug)) {
        motion += 0x18;
        p.start_motion(motion);
    } else switch (weapon_of(p)) {
    case Weapon::Light: motion += 0x48; break;
    case Weapon::Medium: motion += 0x58; break;
    case Weapon::Heavy: motion += 0x50; break;
    }
    constexpr int kOuch = 8;
    people_ports().say(game().restaurant_in(*p.pizzeria()), p.role(), kOuch);
    return motion;
}
bool hits(Person& p, Person& victim, bool outside) {
    if (!has_side(p)) return false;
    int chance; // percent
    if (p.is(Role::Thug)) {
        const int level = company_of(p)->thug_weapon();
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
    p.walk_to(people_ports().random_tile(*p.map(), false));
    if (Node* const n = p.figure()->path().at(int32_t(random().in_range(5, 12)))) p.walk_to(n); // not the whole way
    p.condition() = Condition::Dodging;
}
void hurt(Person& p, Person& by, bool outside) {
    if (!has_side(p)) return;
    const int protection = value_of_weapon(p, kProtection);
    if (!has_side(by)) return;
    const int damage = value_of_weapon(by, kDamage);
    const int loss = protection ? int(100.0 / protection * damage) : 100;
    if (p.health() <= loss) {
        p.health() = 0;
        return;
    }
    p.health() = std::max(p.health() - loss, 0);
    if (!outside) p.show_health();
}
void die(Person& p, Person* killer, bool outside) {
    auto& ports = people_ports();
    if (killer && killer->is(Role::Guard))
        if (Company* const c = company_of(*killer)) {
            ++game().player_of(*c).crimes();
            ports.change_wariness_of_player(c->player(), -5);
        }
    if (p.company() != -1 && (p.is(Role::Gangster) || p.is(Role::Thug))) {
        if (Company* const c = company_of(p)) ++c->gangsters_lost();
        if (Company* const c = company_of(*killer)) ++c->kills();
    }
    City& city = game().own_city();
    ++city.people_killed();
    Node* at = nullptr;
    int direction = 0;
    if (!outside) {
        p.clear_bubble_picture();
        p.redraw();
        at = p.node();
        direction = p.direction_to(*killer);
    }
    if (!p.is(Role::Policeman)) ports.strike_off(*company_of(p), p.id());
    if (!outside) {
        Restaurant* const r = game().restaurant_in(*p.pizzeria());
        p.remove_figure();
        p.set_state(State::Dying);
        ports.create_sprite(p, true, Profession::Any); // for the dead there is another picture
        constexpr int kLastWords = 9;
        ports.say(r, p.role(), kLastWords);
        ports.play(*r, p.is(Role::Gangster) || p.is(Role::Thug) ? Sound::GangsterDies : Sound::Death);
    } else {
        p.set_state(State::Gone);
        game().people_left() = true;
        p.building()->leave(p, false);
    }
    if (p.is(Role::Policeman)) {
        City::PoliceSquad& raid = city.squads()[p.regular_of()];
        ++raid.killed;
        if (raid.killed == raid.officers) ports.end_raid(city, RaidResult::AllKilled, p.regular_of());
        else if (raid.killed + raid.returned == raid.officers) ports.end_raid(city, RaidResult::Over, p.regular_of());
    }
    if (!outside) {
        p.place_at(at);
        p.counter() = p.position().y;
        p.start_motion(direction);
    }
    if (game().followed_person().get() == &p && ports.notify(WindowNews::PersonGone)) {
        game().followed_person() = nullptr;
        game().person_window_outdated() = true;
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
    auto& ports = people_ports();
    p.set_job(Job::None);
    if (p.is(State::DefenceOutside)) return p.wait_or_leave();
    if (!p.is(State::AmbushOutside)) return;
    if (p.company() == game().own_company()) ports.task_event(TaskEvent::StreetFightWon);
    // The couriers of the beaten side disappear too. Everyone who leaves the list moves the others up, so every second one stays.
    for (int i = 0; i < p.building()->visitors().count; ++i) {
        Person& v = *visitor(*p.building(), i);
        if (!v.is(Role::Courier)) continue;
        v.set_state(State::Gone);
        game().people_left() = true;
        ports.strike_off(*company_of(v), v.id());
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
    if (!p.is(Role::Policeman) && p.company() == -1) return;
    const int32_t opponent = p.target();
    Person* const v = person(opponent);
    if (!v || v->is_dead() || !v->inside() || (!v->is(Role::Policeman) && v->company() == -1)) return p.set_state(State::FightOver);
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
            int32_t direction = p.place();
            Node* const n = place_beside(p, opponent, direction);
            p.place() = direction;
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
        p.place() = p.direction_to(*v);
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
    auto& ports = people_ports();
    const int32_t employee = p.partner();
    const auto row = [&](Point at) { return cell_under(*p.map(), at)->state->number / p.map()->columns(); };
    for (int i = 0; i < r.building()->visitors().count; ++i) {
        Person& v = *visitor(*r.building(), i);
        if (v.id() != employee) continue;
        const Point there = v.position();
        // Only the rows of tiles are compared, however far away he is along the row.
        if (std::abs(row({there.x + p.map()->feet_x(), there.y + p.map()->feet_y()}) - row(p.map_position())) >= 5) continue;
        if (p.company() == game().own_company()) ports.task_event(TaskEvent::EmployeeAbducted, v.id());
        v.set_state(State::Abducted);
        v.condition() = Condition::Abducted;
        ports.abducted(r, v);
        v.partner() = p.id();
        return true;
    }
    return false;
}
} // namespace pc2::sim
