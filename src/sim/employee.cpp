// Abilities, wages, training and mood of an employee.
#include "sim/employee.h"
#include <algorithm>
#include "sim/city.h"
#include "sim/city_work_ports.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/game_people.h"
#include "sim/game_queries.h"
#include "sim/host.h"
#include "sim/lock.h"
#include "sim/names.h"
#include "sim/new_list.h"
#include "sim/person.h"
#include "sim/player.h"
#include "sim/portraits.h"
#include "sim/program.h"
#include "sim/restaurant.h"
#include "sim/rounding.h"
#include "sim/texts.h"

namespace pc2::sim {
namespace {
constexpr int32_t kSpace = 16;                  // a phrase
constexpr int32_t kPoor = 20;                   // of motivation and health: shown above the head
int32_t draw(int32_t low, int32_t high) { return int32_t(random().in_range(low, uint32_t(high))); }

// The order of the file.
template <class Visit> void visit_saved(Employee& e, Visit visit) {
    visit(&e.base_skill(), 4); visit(&e.base_speed(), 4); visit(&e.motivation(), 4); visit(&e.base_health(), 4);
    visit(&e.look(), 4);
    visit(&e.portrait(0), 16);
    visit(&e.age(), 4); visit(&e.wage(), 4);
    visit(&e.history(Employee::Ability, 0), Employee::kHistories * Employee::kQuarters * 4);
    visit(&e.person_id(), 4); visit(&e.city(), 4); visit(&e.company(), 4); visit(&e.restaurant(), 4);
    visit(&e.profession(), 1); visit(&e.hours(), 4); visit(&e.duty(), 1);
    visit(&e.pending(Employee::Skill), 16);
}
} // namespace
Person& new_person(Role role, int32_t city, int32_t sex, Restaurant* at, Profession job) {
    Person& p = *static_cast<Person*>(host().allocate(Person::kBytes));
    p.create(role, city, sex, at, job);
    return p;
}

void Employee::create(int32_t city_id, Profession p) {
    vtable() = host().vtable(Class::Employee);
    person_id() = city() = company() = restaurant() = kNobody;
    base_skill() = draw(30, 70);
    base_speed() = draw(30, 70);
    base_health() = draw(30, 70);
    motivation() = draw(30, 70);
    age() = draw(18, 60);
    profession() = p;
    duty() = Duty::FetchStock;
    hours() = 0;
    for (const Value v : {Skill, Speed, Motivation, Health}) pending(v) = 0;
    std::fill_n(&history(Ability, 0), kHistories * kQuarters, 0);
    history(Ability, 0) = ability();
    history(SkillThen, 0) = skill();
    history(SpeedThen, 0) = speed();
    history(MotivationThen, 0) = motivation();
    history(HealthThen, 0) = health();
    if (city_id != -1) {
        Person& figure = new_person(Role::JobSeeker, city_id, p == Profession::ErrandBoy ? 0 : random().next() & 1, nullptr, p);
        program().names->full_name(figure.look(), figure.name(), texts()[kSpace]);
        const int32_t id = add_person(game(), figure);
        set_portrait(figure.look());
        const int32_t number = game().staff().add(this);
        city() = city_id;
        person_id() = id;
        figure.employee() = number;
    }
    wage() = usual_wage(nullptr);
}
void Employee::save(Writer& w) { visit_saved(*this, [&](void* v, uint32_t bytes) { w.write(v, bytes); }); }
void Employee::load(Reader& r) { visit_saved(*this, [&](void* v, uint32_t bytes) { r.read(v, bytes); }); }

// The better a value, the further back in the row of pictures.
void Employee::set_portrait(int32_t new_look) {
    look() = new_look;
    const int32_t values[kPortraitParts] = {motivation(), base_skill(), base_speed(), base_health()};
    for (int part = 0; part < kPortraitParts; ++part) portrait(part) = (portrait_count(part) - 1) * values[part] / 100;
}
Person* Employee::person() { return game().people().at<Person>(person_id()); }
int32_t Employee::history_or_sum(int32_t which, int32_t quarter) {
    const auto h = History(which);
    if (quarter != -1) return history(h, quarter);
    int32_t sum = 0;
    for (int32_t q = 0; q < kQuarters; ++q) sum += history(h, q);
    return sum;
}
void Employee::record_quarter() {
    const int32_t quarter = int32_t(game().clock().days) - 1; // a played day is a quarter. The original does not stop at 100
    history(Ability, quarter) = ability();
    history(SkillThen, quarter) = skill();
    history(SpeedThen, quarter) = speed();
    history(MotivationThen, quarter) = motivation();
    history(HealthThen, quarter) = health();
}

// ---- values ----------------------------------------------------------------------------------------------------------
// Experience: skill grows by one point a year until 50, then falls by five.
int32_t Employee::skill() { return clamp_percent(age() <= 50 ? base_skill() + age() - 25 : base_skill() + (55 - age()) * 5); }
int32_t Employee::speed() { return std::max(base_speed() + (age() > 55 ? (55 - age()) * 3 : 0), 0); }
int32_t Employee::health() { return std::max(base_health() + (age() > 50 ? (50 - age()) * 2 : 0), 0); }
// The average, halved during training. A very low value limits everything.
int32_t Employee::ability() {
    const int32_t a = skill(), b = speed(), c = motivation(), d = health();
    int32_t average = (a + b + c + d) >> 2;
    if (in_training()) average /= 2;
    return std::min(average, std::min({a, b, c, d}) * 4);
}
int32_t Employee::usual_wage(Player* employer) {
    const int32_t percent = employer ? 100 - employer->talent(Talent::Purchaser) * 3 : 100;
    int32_t full = 0;
    switch (profession()) {
    case Profession::Cook: full = ability() * 4 + 375; break;
    case Profession::Manager: full = ability() * 4 + 500; break;
    case Profession::Waiter: full = ability() * 4 + 250; break;
    case Profession::ErrandBoy: full = ability() * 2 + 50; break;
    default: break;
    }
    return truncate(double(percent) * full * 0.01);
}
void Employee::values_changed() { if (Restaurant* const r = restaurant_of(game(), company(), restaurant())) r->staff_changed(); }
void Employee::set_motivation(int32_t v) { motivation() = v; values_changed(); }
void Employee::set_base_skill(int32_t v) { base_skill() = v; values_changed(); }
void Employee::set_base_speed(int32_t v) { base_speed() = v; values_changed(); }
void Employee::set_base_health(int32_t v) { base_health() = v; values_changed(); }
void Employee::set_wage(int32_t v) { wage() = v; values_changed(); }
void Employee::set_duty(Duty d) {
    duty() = d;
    Person* const p = person();
    if (!p) return;
    const Locked figures(game().figures_lock());
    p->set_bubble(d == Duty::AnswerPhone ? Bubble::OnThePhone : Bubble::FetchesStock);
}

void Employee::pass_hour() {
    int32_t* const values[] = {&base_skill(), &base_speed(), &motivation(), &base_health()};
    for (const Value v : {Skill, Speed, Motivation, Health}) {
        const int32_t step = (pending(v) > 0) - (pending(v) < 0);
        *values[v] += step;
        pending(v) -= step;
    }
    Person* const p = person();
    if (!p || is_getting_worse()) return;
    const auto shows = [&](Bubble b) { return p->bubble() == b; };
    const auto clear = [&] { p->set_bubble(Bubble::None); };
    if (shows(Bubble::Bribed)) clear();
    if (base_health() < kPoor) return p->set_bubble(Bubble::Exhausted);
    if (shows(Bubble::Exhausted)) clear();
    if (motivation() < kPoor) return p->set_bubble(Bubble::Unmotivated);
    if (shows(Bubble::Exhausted)) clear();      // the original looks for the wrong sign here, so Unmotivated stays until another one comes
    if (in_training()) return;
    if (shows(Bubble::InTraining)) clear();
    if (!in_treatment() && shows(Bubble::InTreatment)) clear();
}
int32_t Employee::price_of(Measure m) {
    switch (m) {
    case Measure::TrainSkill: return base_skill() * base_skill() / 10;
    case Measure::Bonus: return 50;             // is added to the wage
    case Measure::Treatment: return 500;
    case Measure::TrainSpeed: return base_speed() * base_speed() / 10;
    }
    return 0;
}
void Employee::apply(Measure m) {
    constexpr int32_t kGain = 20;
    switch (m) {
    case Measure::TrainSkill: pending(Skill) = kGain; break;
    case Measure::Bonus:
        set_wage(wage() + price_of(Measure::Bonus));
        set_motivation(std::min(motivation() + kGain, 100));
        break;
    case Measure::Treatment: pending(Health) = kGain; break;
    case Measure::TrainSpeed: pending(Speed) = kGain; break;
    }
    if (!in_training() && !in_treatment()) return;
    Person* const p = person();
    if (!p) return;
    p->set_bubble(in_training() ? Bubble::InTraining : Bubble::InTreatment);
    if (!p->inside() || !p->pizzeria()) return;
    Building& b = *p->pizzeria();
    if (Restaurant* const r = restaurant_of(game(), b.company(), b.premises())) r->update_speeds();
}

// ---- work ---------------------------------------------------------------------------------------------------------------
void Employee::leave_restaurant() {
    Person& p = *person();
    City* home = nullptr;
    if (Restaurant* const r = game().company_or_none(company())->restaurants().at<Restaurant>(restaurant())) {
        city() = r->city();
        home = game().city(r->city());
        constexpr Expense kKinds[] = {Expense::Cooks, Expense::Managers, Expense::Waiters, Expense::Helpers};
        if (profession() < Profession::Count) r->spend(int(kKinds[size_t(profession())]), float(wage()), false, kAll);
    }
    company() = restaurant() = kNobody;
    set_wage(usual_wage(nullptr));
    if (!home) return leave_labour_market();
    p.next_role() = Role::JobSeeker;
    if (p.inside()) {
        p.sent_away() = 1;
        p.set_bubble(Bubble::Dismissed);
    } else {
        p.set_bubble(Bubble::Dismissed);
        p.stop_walking();
    }
    home->add_applicant(this);
}
void Employee::leave_labour_market() {
    if (restaurant() != kNobody) {
        Restaurant* const r = restaurant_of(game(), company(), restaurant());
        if (const int32_t shift = r ? r->shift_of(this) : kNobody; shift != kNobody) r->dismiss(r->staff().at<Shift>(shift), false);
    }
    if (City* const home = game().city(city())) {
        if (Applicant* const a = home->find_applicant(this)) {
            home->remove_applicant(a->employee.get());
            host().release(a);
        }
    }
    Person& p = *person();
    if (p.next_role() == Role::Resident) return;
    p.next_role() = Role::Resident;
    if (p.inside()) p.sent_away() = 1;
    else p.stop_walking();
}

// ---- applicants of a city ---------------------------------------------------------------------------------------------------
Applicant* City::add_new_applicant(Profession p) {
    constexpr int32_t kLazyCity = 7;            // a mission whose applicants have no motivation
    if (p == Profession::Any) p = Profession(random().in_range(0, uint32_t(Profession::Count) - 1));
    auto& e = *static_cast<Employee*>(host().allocate(Employee::kBytes));
    e.create(number(), p);
    constexpr int32_t kLeast = 5, kMost = 20;
    if (!city_work_ports().settings().free_game && special() == kLazyCity) e.set_motivation(draw(kLeast, kMost));
    auto* const a = static_cast<Applicant*>(host().allocate(sizeof(Applicant)));
    *a = {&e, -1};
    e.person()->show_strength();
    applicants().add(a);
    return a;
}
Applicant* City::find_applicant(const Employee* e) {
    for (int32_t i = 0; i < applicants().count; ++i) if (Applicant* const a = applicants().at<Applicant>(i); a->employee.get() == e) return a;
    return nullptr;
}
int32_t City::count_applicants(Profession p) {
    int32_t n = 0;
    for (int32_t i = 0; i < applicants().count; ++i) n += p == Profession::Any || applicants().at<Applicant>(i)->employee->profession() == p;
    return n;
}
List* City::applicants_for(Profession p) {
    List* const found = new_list();
    for (int32_t i = 0; i < applicants().count; ++i) if (Applicant* const a = applicants().at<Applicant>(i); a->employee->profession() == p) found->add(a);
    return found->count ? found : nullptr;      // the original forgets to delete the empty list
}
// Takes the place of the applicant with some probability: always for the last one of his profession, never from four on.
bool City::remove_applicant(Employee* e) {
    Applicant* const a = find_applicant(e);
    const bool removed = a && applicants().remove_item(address_of(a));
    const int32_t left = count_applicants(e->profession());
    if (left == 0 || int32_t(random().in_range(0, 99)) < 100 - left * 30) add_new_applicant(e->profession());
    return removed;
}
} // namespace pc2::sim
