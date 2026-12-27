#include "sim/person.h"
#include <algorithm>
#include <cmath>
#include <iterator>
#include "sim/game.h"
#include "sim/host.h"
#include "sim/lock.h"
#include "sim/map_view.h"
#include "sim/people_internal.h"

namespace pc2::sim {
namespace {
// A bar of 18 pictures shows a value of 0..100.
constexpr int kFullBar = int(Sign::FullBar), kEmptyBar = int(Sign::EmptyBar);
constexpr float kBarPictures = 0.18f;
int16_t bar(int value) { return int16_t(std::max(kEmptyBar - int(value * double(kBarPictures)), kFullBar)); }
} // namespace

namespace {
const Animation* animation_of(Figure& f) {
    AnimationSet& set = *f.animations();
    return f.animation() < 0 || f.animation() >= set.capacity() ? nullptr : &set.animations()[f.animation()];
}
Point position_of(Figure& f) {
    Point p;
    f.animations()->position(f.animation(), p.x, p.y);
    return p;
}
} // namespace

bool Person::fears_gangsters() { return is(Role::Yuppie) || is(Role::BigShot) || is_special_guest(); }

// ---- state -------------------------------------------------------------------------------------------------------
void Person::set_state(State s) {
    const Locked lock(game().figures_lock());
    state() = s;
    if (s != State::DeadVermin && s != State::Gone) return;
    remove_figure();
    map() = nullptr;
}
void Person::set_job(Job j) {
    const Locked lock(game().figures_lock());
    job() = j;
}
void Person::pause_for(int seconds) { pause() = seconds * 5; } // five steps a second
void Person::halt() {
    if (is_walking()) stop_walking();
    else stop_motion();
}
void Person::halt_and_leave() {
    if (is_moving()) halt();
    set_state(State::GoingToExit);
}

// ---- the picture above the head ----------------------------------------------------------------------------------
void Person::set_bubble(Bubble b) {
    if (!figure()) return;
    bubble() = b;
    Sign& picture = reinterpret_cast<Sign&>(figure()->bubble());
    // Complaints vanish after a while, whatever they are about.
    const auto complaint = [&](Sign s) { picture = s; bubble() = Bubble::Fading; };
    constexpr int32_t kLittle = 20;                         // percent
    switch (b) {
    case Bubble::None:
        picture = Sign::None;
        if (Employee* const e = game().staff().at<Employee>(employee()); e && hidden()) {
            if (e->is_getting_worse()) picture = Sign::Bribed;
            else if (e->health() < kLittle) picture = Sign::Ill;
            else if (e->motivation() < kLittle) picture = Sign::Unmotivated;
            else if (e->in_training()) picture = Sign::InTraining;
            else if (e->in_treatment()) picture = Sign::InTreatment;
        }
        break;
    case Bubble::Hungry: picture = Sign::HungryClock; break;
    case Bubble::GaveUp: picture = Sign::GivesUp; break;
    case Bubble::WantsWaiter: picture = Sign::WaiterClock; break;
    case Bubble::NoWaiterCame: complaint(Sign::NoWaiterCame); break;
    case Bubble::Mayor:
    case Bubble::LabourOfficial: picture = Sign::LabourOfficial; break;
    case Bubble::WantsPizza: picture = Sign::PizzaClock; break;
    case Bubble::NoPizzaCame: complaint(Sign::NoPizzaCame); break;
    case Bubble::Served: picture = Sign::Pays; break;
    case Bubble::Verdict: picture = Sign(verdict()); break;
    case Bubble::Empty: picture = Sign::None; break;
    case Bubble::NoIngredients: complaint(Sign::NoIngredients); break;
    case Bubble::Fading: break;
    case Bubble::SawGangster: complaint(Sign::DislikesPunks); break;
    case Bubble::NoWaiter: complaint(Sign::NoWaiter); break;
    case Bubble::NoCook: complaint(Sign::NoCook); break;
    case Bubble::NoChair: complaint(Sign::NoChair); break;
    case Bubble::FetchesStock: picture = Sign::ErrandBoy; break;
    case Bubble::OnThePhone: picture = Sign::Telephone; break;
    case Bubble::OffDuty: complaint(Sign::OffDuty); break;
    case Bubble::Dismissed: picture = Sign::Dismissed; break;
    case Bubble::Disgusted: complaint(Sign::FearsVermin); break;
    case Bubble::CarriesParcel: picture = Sign::Parcel; break;
    case Bubble::PizzaIsComing: picture = Sign::NobodyThere; break;
    case Bubble::HygieneOfficial: picture = Sign::HygieneOfficial; break;
    case Bubble::TradeOfficial: picture = Sign::TradeOfficial; break;
    case Bubble::HygieneOfficialInside: picture = Sign::HygieneOfficialInside; break;
    case Bubble::LabourOfficialInside: picture = Sign::LabourOfficialInside; break;
    case Bubble::TradeOfficialInside: picture = Sign::TradeOfficialInside; break;
    case Bubble::Abducted: picture = Sign::Arrested; break;
    case Bubble::Frightened: picture = Sign::FearsGangster; break;
    case Bubble::TooCold: picture = Sign::TooCold; break;
    case Bubble::FearsBomb: picture = Sign::FearsBomb; break;
    case Bubble::InTraining: picture = Sign::InTraining; break;
    case Bubble::CarriesBomb: picture = Sign::Bomb; break;
    case Bubble::ClosingSoon: complaint(Sign::ClosingSoon); break;
    case Bubble::Exhausted: picture = Sign::Ill; break;
    case Bubble::Bribed: picture = Sign::Bribed; break;
    case Bubble::Unmotivated: picture = Sign::Unmotivated; break;
    case Bubble::InTreatment: picture = Sign::InTreatment; break;
    }
}
void Person::show_bubble_picture(int picture) {
    if (figure()) figure()->bubble() = int16_t(picture);
}
void Person::show_on_screen() {
    if (!map() || !figure() || !figure()->animations()) return;
    const Point p = position();
    const Point corner = map()->corner_of_view({p.x + kFeet.x, p.y + kFeet.y});
    move_view(game(), *map(), corner.x, corner.y);
}
void Person::clear_bubble_picture() { show_bubble_picture(-1); }
void Person::show_health() {
    if (figure() && !is_dead()) figure()->bubble() = bar(health());
}
void Person::show_strength() {
    if (!figure()) return;
    Employee& e = *game().staff().at<Employee>(employee());
    const int ability = e.ability();
    constexpr int16_t kProfessions[] = {0x2c, 0x2e, 0x2d, 0x2b};
    if (e.profession() < Profession::Count) figure()->bubble() = kProfessions[size_t(e.profession())];
    figure()->second_bubble() = bar(ability);
}

// ---- the figure ----------------------------------------------------------------------------------------------------
bool Person::remove_figure() {
    if (!figure()) return false;
    // The original deletes the figure without a lock, while the thread that draws the map may just go through all of them.
    const Locked lock(game().figures_lock());
    if (!figure()) return false;
    Figure& s = *figure();
    const bool was_on_map = map()->remove_figure(s);
    if (s.animations()) s.animations()->remove(s.animation());
    map_ports().library().signs()->remove(s.person());
    s.path().destroy();
    host().release(&s);
    figure() = nullptr;
    return was_on_map;
}
void Person::place_at(Point p) {
    if (figure()) figure()->animations()->set_position(figure()->animation(), p.x - kFeet.x, p.y - kFeet.y);
}
void Person::place_at(Node* n) {
    if (!figure()) return;
    figure()->node() = n;
    place_at(Point{n->x, n->y});
}
Point Person::position() { return figure() ? position_of(*figure()) : Point{}; }
Point Person::map_position() {
    const Point p = position();
    return {p.x + map()->feet_x(), p.y + map()->feet_y()};
}
Cell* Person::cell() {
    if (!figure()) return nullptr;
    const Point p = position();
    return cell_under(*map(), figure()->person() == -1 ? Point{p.x + kFeet.x, p.y + kFeet.y} : map_position());
}
void Person::redraw() {
    const Locked lock(game().figures_lock());
    if (!figure()) return;
    Rect& r = figure()->drawn();
    r.left -= map()->view_x(); r.right -= map()->view_x();
    r.top -= map()->view_y(); r.bottom -= map()->view_y();
    map_ports().changed_area().add(r);
}
void Person::set_gait(int32_t g) { if (figure()) figure()->first_sequence() = g; }
int32_t Person::gait() { return figure() ? figure()->first_sequence() : 0; }

// ---- motions ---------------------------------------------------------------------------------------------------------
void Person::start_motion(int32_t m) {
    if (m == kNoMotion || !figure() || !figure()->animations()) return;
    figure()->animations()->start(figure()->animation(), m);
    figure()->sequence() = m;
}
// The original hands over the motion's number where the number of a segment is meant. It is above 15 for the exterminator, who is the
// only user, so nothing starts; but the motion is noted down.
void Person::start_last_part(int32_t m) {
    if (m == kNoMotion || !figure() || !figure()->animations()) return;
    figure()->animations()->start_segment(figure()->animation(), m, true);
    figure()->sequence() = m;
}
void Person::stop_motion() {
    if (!figure() || !figure()->animations()) return;
    figure()->animations()->stop(figure()->animation());
    figure()->sequence() = kNoMotion;
    if (!figure()->path().count) figure()->path_position() = -1;
}
void Person::set_speed(double skill) {
    if (figure() && figure()->animations()) figure()->animations()->set_speed(figure()->animation(), skill * 0.01 + 0.6);
}
void Person::double_speed() {
    if (!figure() || !figure()->animations()) return;
    const Animation* const a = animation_of(*figure());
    figure()->animations()->set_speed(figure()->animation(), a ? a->speed * 2 : 0);
}
void Person::halve_speed() {
    if (!figure() || !figure()->animations()) return;
    const Animation* const a = animation_of(*figure());
    figure()->animations()->set_speed(figure()->animation(), a ? a->speed * 0.5 : 0);
}
bool Person::is_moving() {
    if (!figure()) return false;
    if (figure()->waiting_side() != -1 && map()->must_wait(*figure())) return true;
    const Animation* const a = animation_of(*figure());
    return a && a->running;
}
bool Person::is_walking() { return is_moving() && figure()->path_position() != -1; }
void Person::restart_animation() {
    if (figure() && figure()->animations()) figure()->animations()->restart_clock(figure()->animation());
}

// ---- geometry ------------------------------------------------------------------------------------------------------
// 1 is down the screen, 3 right, 5 up, 7 left.
int Person::direction_to(Point p) {
    if (!figure()) return 0;
    const Point here = map_position();
    const double dx = p.x - here.x, dy = p.y == here.y ? 1 : p.y - here.y;
    constexpr float kPi = 3.14159f, kTwoPi = 6.28318f, kHalfStep = 0.3926987648010254f, kStepsPerRadian = 1.273240566253662f; // the original's values
    double angle = std::atan(dx / dy);
    if (dy < 0) angle += double(kPi);
    else if (dx < 0) angle += double(kTwoPi);
    const int step = int((angle + double(kHalfStep)) * double(kStepsPerRadian));
    return (step + 1) & 7;
}
int Person::direction_to(Person& other) {
    if (!other.figure() || !other.figure()->animations()) return 0;
    const Point p = other.position();
    return direction_to(Point{p.x + map()->feet_x(), p.y + map()->feet_y()});
}
bool Person::is_near(Person& other, int distance) {
    const Point a = position(), b = other.position();
    const int dx = b.x - a.x, dy = b.y - a.y;
    return dx * dx + dy * dy * 4 < distance * distance; // the view from above is half as high as wide
}
} // namespace pc2::sim
