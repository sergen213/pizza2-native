// Entering and leaving restaurants, errands at other buildings.
#include "sim/host.h"
#include "sim/company.h"
#include "sim/goals.h"
#include "sim/missions.h"
#include "sim/names.h"
#include "sim/people_internal.h"
#include "sim/program.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"
#include "sim/visits.h"

namespace pc2::sim {
namespace {
// Motions of figures that enter: a standing motion towards the room, or what they carry.
constexpr int32_t kStandInDoor = 0x0c, kCookEnters = 0x14, kWaiterEnters = 0x34, kCarrierEnters = 0x1c;
// Gaits: numbers of the first walking motion with something in the hands.
constexpr int32_t kEmptyHands = 0, kWithBox = 0x10, kThugInHandcuffs = 0x28, kCourierInHandcuffs = 0x20, kPunkInHandcuffs = 0x10, kOnMoped = 0x30;

constexpr int32_t kExploding = 0x12378d6;                       // in the place of a police station's number
Profession profession_of(Person& p) { return p.is(Role::JobSeeker) ? game().staff().at<Employee>(p.employee())->profession() : Profession::Any; }

void stop_looking_for_pizzeria(Person& p) {
    p.start_countdown(Countdown::UntilHungry);
    p.searching() = false;
    p.found() = false;
}
void go_home(Person& p) { p.go_to(p.need_home(), Errand::GoHome); }

// The mission "do not let punks or couriers ...": a few visits are allowed.
void count_unwanted_visit() {
    constexpr int kGoal = 14, kAllowed = 3;
    Goals& goals = users_goals();
    for (int slot = 0; slot < Goals::kActive; ++slot) {
        if (goals.kind(slot) != kGoal) continue;
        goals.add_progress(kGoal);
        if (goals.progress(kGoal) > kAllowed) lose_campaign();
    }
}
} // namespace

// ---- the figure on another map ---------------------------------------------------------------------------------------
void Person::take_next_role() {
    if (next_role() == Role::JobSeeker) {
        make_plan();
        show_strength();
    } else if (next_role() == Role::Resident) {
        role() = Role::Resident;
        set_state(State::AtBuilding);
        has_plan() = false;
    }
}
void Person::change_map(bool into_restaurant, Map* m) {
    const Locked figures(game().figures_lock());
    const Locked drawing(game().drawing_lock());
    remove_figure();
    if (next_role() != kSameRole && next_role() != Role::Resident) role() = next_role();
    map() = m;
    this->create_figure(into_restaurant, this->role(), into_restaurant ? Profession::Any : profession_of(*this));
    place_at(into_restaurant ? m->random_entrance() : footpath(*m, pizzeria()->door()));
    if (next_role() != kSameRole) take_next_role();
    next_role() = Person::kSameRole;
}
// Somebody in the street gets or loses a job, or retires.
void change_role(Person& p) {
    const Locked figures(game().figures_lock());
    const Locked drawing(game().drawing_lock());
    Node* const at = p.node();
    p.set_bubble(Bubble::None);
    if (p.next_role() != Role::Resident) p.role() = p.next_role();
    p.remove_figure();
    p.create_figure(false, p.role(), profession_of(p));
    p.place_at(at);
    p.take_next_role();
    go_home(p);
    p.next_role() = Person::kSameRole;
}

// ---- restaurants -------------------------------------------------------------------------------------------------------
void Person::enter_restaurant() {
    Restaurant* const found_here = pizzeria() ? game().restaurant_in(*pizzeria()) : nullptr;
    if (!found_here || found_here->is_locked() || is(Role::JobSeeker)) return turn_back(true);
    Restaurant& r = *found_here;
    found() = false;
    inside() = true;
    hidden() = true;
    pizzeria()->enter(*this);
    redraw();
    change_map(true, r.map().get());
    if (is_fighter()) {
        condition() = Condition::None;
        target() = -1;
        show_health();
    }

    const bool own = r.company() == game().own_player_company();
    if (is(Role::Punk)) {
        ++r.visits_by_punks();
        if (own && job() == Job::PlantBomb) count_unwanted_visit();
    } else if (is(Role::Gangster)) ++r.visits_by_gangsters();
    else if (is(Role::Thug)) ++r.visits_by_thugs();
    else if (is(Role::Courier) && job() < Job::Abduct) {
        ++r.visits_by_couriers();
        if (own) count_unwanted_visit();
    }

    int32_t motion = kStandInDoor;
    switch (role()) {
    case Role::Official:
        if (partner() == 0) set_bubble(Bubble::HygieneOfficialInside);
        else if (partner() == 1) set_bubble(Bubble::LabourOfficialInside);
        else if (partner() == 2) set_bubble(Bubble::TradeOfficialInside);
        break;
    case Role::Policeman: case Role::Guard: case Role::Gangster:
        take_weapon();
        motion = gait() + kCarrierEnters;
        break;
    case Role::Cook: motion = kCookEnters; break;
    case Role::Waiter: motion = kWaiterEnters; break;
    case Role::ErrandBoy: {
        const Duty duty = game().staff().at<Employee>(employee())->duty();
        set_bubble(duty == Duty::AnswerPhone ? Bubble::OnThePhone : Bubble::FetchesStock);
        Stock* const s = job() == Job::FillStock ? r.stock(goal()) : nullptr;
        const bool carries = s && s->grams > 0;
        set_gait(carries ? kWithBox : kEmptyHands);
        if (carries) motion = kCarrierEnters;
        break;
    }
    case Role::Courier:
        set_gait(job() == Job::None ? kEmptyHands : kWithBox);
        if (job() == Job::None) break;
        motion = kCarrierEnters;
        switch (job()) {
        case Job::ReleaseRats: case Job::ReleaseCockroaches: case Job::ReleaseWoodworms: case Job::PlantStinkBomb: set_bubble(Bubble::CarriesParcel); break;
        case Job::PlantFireBomb: set_bubble(Bubble::CarriesBomb); break;
        default: break;
        }
        break;
    case Role::Exterminator: r.switch_off(true); break;
    default: break;
    }
    start_motion(motion);
    stop_motion();
    set_state(!r.closed() && !r.pending_change() ? State::Deciding : State::AtExit);
}

namespace {
void send_errand_boy(Person& p, Restaurant& r, City& city) {
    if (p.job() == Job::FillStock) {
        if (p.return_stock(r)) {
            p.set_gait(kEmptyHands);
            p.end_shift(&r);
            return go_home(p);
        }
        p.set_gait(kOnMoped);
        Company* const c = game().company_or_none(r.company());
        Warehouse* const warehouse = c ? c->warehouse_for(&r) : nullptr;
        p.go_to(warehouse ? *warehouse->building() : *city.nearest_department_store(*p.pizzeria()), Errand::CollectStock);
    } else if (p.job() == Job::DeliverPizza) {
        p.set_gait(kOnMoped);
        Person* const guest = person(p.partner());
        if (guest && guest->is(State::WaitingForCourier) && guest->hidden() && guest->building()) p.go_to(*guest->building(), Errand::HandOverPizza);
        else p.go_to(*r.building(), Errand::Visit);
    }
}
// The headquarters where an abducted employee is brought. Null when nobody waits for him there any more.
Building* den_of(Person& kidnapper) {
    Company* const gang = game().company_or_none(kidnapper.hired_by());
    return gang ? gang->headquarters().get() : nullptr;
}
// He looks for work again, as if he had been dismissed.
void set_free(Person& p) {
    p.condition() = Condition::None;
    p.partner() = -1;
    p.set_bubble(Bubble::None);
    if (Employee* const e = game().staff().at<Employee>(p.employee()); e && game().company_or_none(e->company())) e->leave_restaurant();
    p.go_to(p.need_home(), Errand::GoHome);
}
} // namespace
void Person::leave_restaurant() {
    Building& here = *pizzeria();
    Restaurant* const r = game().restaurant_in(here);
    inside() = false;
    here.leave(*this, false);
    hidden() = false;
    window_ports().sound().adapt_ambience(r);
    set_bubble(Bubble::None);
    stop_looking_for_pizzeria(*this);
    set_state(State::Travelling);
    redraw();
    change_map(false, game().cities().at<City>(here.city())->map().get());
    City& home_city = *game().cities().at<City>(city());
    if (is_fighter()) clear_bubble_picture();
    if (is(Role::Official)) {
        if (partner() == 0) set_bubble(Bubble::HygieneOfficial);
        else if (partner() == 1) set_bubble(Bubble::LabourOfficial);
        else if (partner() == 2) set_bubble(Bubble::TradeOfficial);
    } else if (is(Role::Policeman) || is(Role::Guard) || is(Role::Gangster)) take_weapon();
    else if (is(Role::Exterminator)) r->switch_on(true);

    if (condition() == Condition::OnHoliday) go_to_stadium(*this);
    else if (condition() == Condition::Arrested) {
        if (is(Role::Punk)) set_gait(kPunkInHandcuffs);
        else if (is(Role::Thug)) set_gait(kThugInHandcuffs);
        else if (is(Role::Courier)) set_gait(kCourierInHandcuffs);
        go_home(*this);
    } else if (condition() == Condition::Abducted) {
        if (is(Role::ErrandBoy)) {
            orders().clear();
            return_stock(*r);
            set_gait(kEmptyHands);
        }
        // His kidnapper may have been shot in the meantime, or his gang may be gone. The original crashes then.
        Person* const kidnapper = person(partner());
        if (Building* const den = kidnapper ? den_of(*kidnapper) : nullptr) {
            go_to(*den, Errand::Report);
            set_bubble(Bubble::Abducted);
        } else set_free(*this);
    } else if (!off_duty() && !sent_away()) {
        if (is(Role::ErrandBoy)) send_errand_boy(*this, *r, home_city);
        else follow_plan();
    } else {
        if (is(Role::ErrandBoy)) {
            orders().clear();
            end_shift(r);
        }
        if (job() == Job::LeaveCity) {
            // The original looks up building number 34 of the city, where it certainly means the type 34, a train station.
            go_to(*game().played_city().buildings().at<Building>(int32_t(BuildingType::TrainStation)), Errand::LeaveCity);
            sent_away() = false;
        } else if (has_plan()) {
            if (!plan(time_zone())) move_home(int(BuildingType::Residence), &need_home());
            go_to(*plan(time_zone()), Errand::FollowPlan);
            sent_away() = false;
            aim() = plan(time_zone());
        } else {
            go_home(*this);
            sent_away() = false;
        }
    }
    pizzeria() = nullptr;
}
void Person::turn_back(bool from_restaurant) {
    Restaurant* const r = from_restaurant && pizzeria() ? game().restaurant_in(*pizzeria()) : nullptr;
    if (has_plan()) {
        if (from_restaurant) {
            stop_looking_for_pizzeria(*this);
            set_bubble(Bubble::None);
            set_state(State::Travelling);
        }
        return follow_plan();
    }
    switch (role()) {
    case Role::Official:
        set_job(Job::None);
        condition() = Condition::None;
        if (r) r->official_expected()[partner()] = false;
        return follow_plan();
    case Role::Policeman: case Role::Punk: case Role::Guard: case Role::Gangster: case Role::Thug: case Role::Courier: return give_up_job();
    case Role::JobSeeker: case Role::Cook: case Role::Manager: case Role::Waiter:
        if (from_restaurant) end_shift(r);
        return go_home(*this);
    case Role::ErrandBoy:
        if (from_restaurant) {
            if (r) return_stock(*r);
            end_shift(r);
        }
        set_job(Job::None);
        set_gait(kEmptyHands);
        return go_home(*this);
    case Role::Mayor: case Role::Exterminator:
        set_job(Job::None);
        return follow_plan();
    default: return;
    }
}

// ---- staff ---------------------------------------------------------------------------------------------------------------
// The end of a shift costs motivation. How much depends on the restaurant.
void Person::end_shift(Restaurant* r, bool over) {
    if (bool(off_duty()) == over) return;
    off_duty() = over;
    if (!r || !(is(Role::Cook) || is(Role::Waiter) || is(Role::ErrandBoy))) return;
    const int costs = r->motivation_loss(role());
    if (Employee* const e = game().staff().at<Employee>(employee())) e->set_motivation(std::max(e->motivation() - costs, 0));
}
bool Person::return_stock(Restaurant& r) {
    if (job() != Job::FillStock) return false;
    Stock* const s = r.stock(goal());
    if (!s || s->grams <= 0) return false;
    set_job(Job::None);
    s->grams = 0;
    return true;
}
StaffProblem staff_problem(Person& p) {
    Employee& e = *game().staff().at<Employee>(p.employee());
    if (e.company() != game().own_player_company()) return StaffProblem::None;
    if (e.health() < Employee::kExhaustedBelow) return StaffProblem::Exhausted;
    if (e.pending(Employee::Skill) > 0 || e.pending(Employee::Speed) > 0) return StaffProblem::InTraining;
    if (e.pending(Employee::Health) > 0) return StaffProblem::InTreatment;
    if (e.motivation() < Employee::kUnmotivatedBelow) return StaffProblem::Unmotivated;
    return p.is(Role::ErrandBoy) && e.duty() != Duty::FetchStock ? StaffProblem::DeliversPizza : StaffProblem::None;
}

// ---- the stadium -----------------------------------------------------------------------------------------------------------
void go_to_stadium(Person& p) { p.go_to(*game().played_city().random_building(BuildingType::Stadium, nullptr, false), Errand::Holiday); }
void invite_to_stadium(Person& p) {
    p.condition() = Condition::OnHoliday;
    if (p.inside()) return;
    stop_looking_for_pizzeria(p);
    go_to_stadium(p);
}
void end_of_match(Person& p) {
    p.condition() = Condition::None;
    if (!p.inside()) p.follow_plan();
}

// ---- errands ---------------------------------------------------------------------------------------------------------------
namespace {
void hand_over_pizza(Person& p) {
    p.set_job(Job::None);
    Employee& e = *game().staff().at<Employee>(p.employee());
    Restaurant* const r = game().restaurant(e.company(), e.restaurant());
    if (!r) return go_home(p);
    if (Person* const guest = person(p.partner()); guest && guest->is(State::WaitingForCourier)) {
        if (Order* const sale = r->order_of(p.partner())) {
            if (r->company() == game().own_player_company()) {
                game().missions().note(Mission::Deliveries, 1);
                game().missions().check(Mission::Deliveries);
            }
            constexpr int kDeliveries = 0x16; // line of the accounts
            r->earn(kDeliveries, sale->sale.revenue, kAll);
            guest->searching() = false;
            guest->found() = false;
            guest->set_state(State::AtBuilding);
            guest->set_bubble(Bubble::None);
        }
        if (guest->hidden() && guest->building()) guest->building()->hide_signs(*game().played_city().map(), Building::kPhone);
    }
    p.go_to(*r->building(), Errand::Visit);
}
void collect_stock(Person& p) {
    Employee& e = *game().staff().at<Employee>(p.employee());
    Building* const shop = p.building().get();
    Restaurant* const r = game().restaurant(e.company(), e.restaurant());
    if (!r) return go_home(p);
    p.go_to(*r->building(), Errand::Visit);
    Stock* const s = r->stock(p.goal());
    if (!s) return;
    Company* const c = game().company_or_none(r->company());
    if (Warehouse* const warehouse = c ? c->warehouse_in(shop) : nullptr) {
        Stock* const taken = warehouse->take(r->number());
        if (!taken) {
            s->grams = 0;
            return p.set_bubble(Bubble::NoIngredients);
        }
        s->grams = Stock::kFull;
        s->price = taken->price;
        s->freshness = s->fresh_when_bought = taken->freshness;
        s->keeping = taken->keeping;
        return host().release(taken);
    }
    constexpr int kShopKeeping = 40, kShopFreshness = 600;
    s->grams = Stock::kFull;
    s->price = float(c->ingredient_price(*game().cities().at<City>(r->city()), nullptr));
    s->keeping = kShopKeeping;
    s->freshness = s->fresh_when_bought = kShopFreshness;
}

void forget_fight(Person& p) {
    if (!p.is_fighter()) return;
    p.condition() = Condition::None;
    p.target() = -1;
}
Person& create_gangster(Role role, int32_t city) {
    Person& p = new_person(role, city);
    const int32_t title = role == Role::Thug ? text_id::kThugName : role == Role::Gangster ? text_id::kGangsterName : text_id::kGuardName;
    program().names->with_first_name(0, p.name(), texts()[title]);
    return p;
}
// An abducted employee works for the gang from now on: the more dangerous his profession, the better.
void report(Person& p) {
    if (p.building()->destroyed()) return p.turn_back(false);
    forget_fight(p);
    if (p.condition() == Condition::Abducted) {
        Building& b = *p.building();
        if (!game().company_or_none(b.company())) return set_free(p);   // the gang went bankrupt while he was on his way
        Role role = Role::Courier;
        if (Employee* const e = game().staff().at<Employee>(p.employee())) {
            p.set_state(State::Gone);
            if (e->profession() == Profession::Cook || e->profession() == Profession::Waiter) role = Role::Thug;
            else if (e->profession() == Profession::Manager) role = Role::Gangster;
        }
        Person& gangster = create_gangster(role, p.city());
        add_person(game(), gangster);
        Company& c = *game().company_or_none(b.company());
        const int limit = c.most_staff(role);
        if (c.available(int32_t(role)) + 1 < limit) {
            gangster.appear_at(b, true);
            c.hire(gangster.id(), role);
            gangster.home() = &b;
        }
    }
    p.set_job(Job::None);
    p.hide_in(p.building().get());
}

void blow_up(Person& p, Building& b, Blast kind) {
    game().played_city().start_explosion(int32_t(kind), b);
    give_up_jobs_at(game(), &b, true, &p);
}
void attack_headquarters(Person& attacker) {
    Building& b = *attacker.building();
    attacker.hide_in(&b);
    if (b.destroyed()) return attacker.turn_back(false);
    forget_fight(attacker);
    const bool gangster = attacker.is(Role::Gangster);
    if (gangster) {
        attacker.set_state(State::AmbushOutside);
        constexpr int32_t kPage = 10;
        if (b.company() == game().own_player_company()) tell_of_attack(b, statement::kAttackOnHeadquarters, Game::HeadquartersView, kPage);
    }
    int defenders = 0;
    for (int i = 0; i < b.visitors().count; ++i) {
        Person& v = *visitor(b, i);
        if (!v.is_fighter() || v.is(State::AmbushOutside) || v.is_dead()) continue;
        ++defenders;
        if (gangster) v.set_state(State::DefenceOutside);
    }
    if (!attacker.is(Role::Courier)) return;
    Company& c = *game().company_or_none(attacker.hired_by());
    if (defenders) {
        attacker.set_state(State::Gone);
        game().people_left() = true;
        c.lose(attacker.id());
        b.leave(attacker, false);
        ++c.bombs_foiled();
        ++game().player_of(*game().company_or_none(b.company())).crimes();
        return;
    }
    blow_up(attacker, b, Blast::Headquarters);
    b.destroyed() = true;
    b.station() = kExploding;
    attacker.settle_in(*c.headquarters());
    attacker.set_gait(kEmptyHands);
    ++c.bombs_set();
    if (attacker.hired_by() == game().own_player_company()) {
        constexpr int kBlowUpHeadquarters = 20, kBlowUpAnything = 29;
        users_goals().add_progress(kBlowUpHeadquarters);
        users_goals().add_progress(kBlowUpAnything);
    }
}
void arrive_at_warehouse(Person& p) {
    Building& b = *p.building();
    if (p.is(Role::Supplier)) {
        p.set_gait(kEmptyHands);
        if (Warehouse* const warehouse = game().warehouse(b.company(), b.premises())) warehouse->restock();
        return p.go_to(p.need_home(), Errand::Disappear);
    }
    if (!p.is(Role::Courier)) return;
    Company& c = *game().company_or_none(p.hired_by());
    blow_up(p, b, Blast::Warehouse);
    b.destroyed() = true;
    b.station() = kExploding;
    p.settle_in(*c.headquarters());
    p.set_gait(kEmptyHands);
    if (b.company() == game().own_player_company()) tell_of_attack(b, statement::kAttackOnWarehouse, -1, -1);
}

void disappear(Person& p) {
    p.set_state(State::Gone);
    game().people_left() = true;
    p.hidden() = true;
}
void arrive_at_home(Person& p) {
    City& city = game().played_city();
    const auto leave_game = [&] {
        p.set_state(State::Gone);
        game().people_left() = true;
    };
    switch (p.role()) {
    case Role::Policeman: {
        PoliceSquad& raid = city.squads()[p.squad()];
        ++raid.returned;
        if (raid.killed + raid.returned == raid.officers) city.end_raid(RaidResult::Over, p.squad());
        leave_game();
        break;
    }
    case Role::FlyerBoy: leave_game(); break;
    case Role::Punk: case Role::Thug: case Role::Courier: {
        if (p.need_home().type() != BuildingType::Police || p.condition() != Condition::Arrested) break;
        ++city.gangsters_jailed();
        p.redraw();
        if (Company* const c = game().company_or_none(p.hired_by())) {
            c->dismiss(p.id());
            p.hired_by() = -1;
        }
        p.condition() = Condition::None;
        p.make_plan();
        Building* const only = city.random_building(BuildingType::Jail, nullptr, false);
        Building& jail = only ? *only : p.need_home();
        // His dismissal has already sent him there on foot. The original keeps that way: he goes on with it from the wrong end, walks off the map, and it
        // crashes. Nobody else is put somewhere while he has a way.
        if (p.figure()) p.map()->end_way(*p.figure());
        p.place_at(footpath(*city.map(), jail.door()));
        p.set_gait(kEmptyHands);
        p.wait_or_leave();
        p.stop_motion();
        return p.hide_in(&jail);
    }
    default: break;
    }
    p.hide_in(p.building().get());
}
} // namespace

void do_errand(Person& p, Errand e) {
    switch (e) {
    case Errand::Visit: return p.enter_restaurant();
    case Errand::Report: return report(p);
    case Errand::GoHome: return arrive_at_home(p);
    case Errand::CollectStock: return collect_stock(p);
    case Errand::HandOverPizza: return hand_over_pizza(p);
    case Errand::Warehouse: return arrive_at_warehouse(p);
    case Errand::Disappear: return disappear(p);
    case Errand::JoinRaid:
        if (p.building()->type() == BuildingType::Restaurant) p.enter_restaurant();
        return;
    case Errand::AttackHeadquarters: return attack_headquarters(p);
    default: return p.hide_in(p.building().get());
    }
}
void arrive_at_stadium(Person& p) {
    p.hide_in(p.building().get());
    p.set_state(State::Travelling);
}

// ---- orders from a company -----------------------------------------------------------------------------------------------
void send_official(Person& p, Restaurant& r, int office, int bribed_by, bool bribed) {
    if (bribed) p.condition() = Condition::Bribed;
    r.official_expected()[office] = true;
    p.go_to(*r.building(), Errand::Visit);
    p.set_job(Job::Inspect);
    p.counter() = 1;
    p.target() = bribed_by;
    if (office == 0) p.set_bubble(Bubble::HygieneOfficial);
    else if (office == 1) p.set_bubble(Bubble::LabourOfficial);
    else if (office == 2) p.set_bubble(Bubble::TradeOfficial);
    p.partner() = office;
}
void send_courier(Person& p, Restaurant& r, Job j) {
    p.set_gait(kWithBox);
    p.go_to(*r.building(), Errand::Visit);
    p.set_job(j);
    p.set_bubble(j == Job::PlantFireBomb ? Bubble::CarriesBomb : Bubble::CarriesParcel);
}
void send_bomber(Person& p, Building& b, Job j) {
    p.set_job(j);
    p.set_bubble(Bubble::CarriesBomb);
    p.set_gait(kWithBox);
    p.go_to(b, j == Job::BlowUpWarehouse ? Errand::Warehouse : Errand::AttackHeadquarters);
}
void send_to_restaurant(Person& p, Restaurant& r, Job j) {
    p.go_to(*r.building(), Errand::Visit);
    p.set_job(j);
}
void send_armed(Person& p, Restaurant& r, Job j) {
    p.take_weapon();
    send_to_restaurant(p, r, j);
}
bool can_be_deleted(Person& p) {
    if (p.is(State::Gone) || p.is(State::DeadVermin)) {
        if (p.inside()) {
            p.pizzeria()->leave(p, false);
            return true;
        }
        if (p.hidden()) {
            if (p.building()) p.building()->leave(p, false);
            return true;
        }
    }
    return p.is(Role::Resident) && p.hidden() && !p.inside();
}
} // namespace pc2::sim
