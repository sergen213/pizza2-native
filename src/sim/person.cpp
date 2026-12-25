#include "sim/person.h"
#include <algorithm>
#include <cmath>
#include <iterator>
#include "sim/game.h"
#include "sim/host.h"
#include "sim/lock.h"
#include "sim/people_ports.h"

namespace pc2::sim {
namespace {
PeoplePorts* g_ports;
// A bar of 18 pictures shows a value of 0..100.
constexpr int kFullBar = 0x88, kEmptyBar = 0x99;
constexpr float kBarPictures = 0.18f;
int16_t bar(int value) { return int16_t(std::max(kEmptyBar - int(value * double(kBarPictures)), kFullBar)); }
} // namespace
void set_people_ports(PeoplePorts& p) { g_ports = &p; }
PeoplePorts& people_ports() { return *g_ports; }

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
    int16_t& picture = figure()->bubble();
    // Complaints vanish after a while, whatever they are about.
    const auto complaint = [&](int16_t p) { picture = p; bubble() = Bubble::Fading; };
    switch (b) {
    case Bubble::None:
        picture = -1;
        if (Employee* const e = game().staff().at<Employee>(employee()); e && hidden()) {
            if (e->is_getting_worse()) picture = 0x78;
            else if (e->health() < 20) picture = 0x75;
            else if (e->motivation() < 20) picture = 0x74;
            else if (e->in_training()) picture = 0x76;
            else if (e->in_treatment()) picture = 0x77;
        }
        break;
    case Bubble::Hungry: picture = 0x19; break;
    case Bubble::GaveUp: picture = 0x29; break;
    case Bubble::WantsWaiter: picture = 0x3f; break;
    case Bubble::NoWaiterCame: complaint(0x4f); break;
    case Bubble::Mayor:
    case Bubble::LabourOfficial: picture = 0x7e; break;
    case Bubble::WantsPizza: picture = 0x50; break;
    case Bubble::NoPizzaCame: complaint(0x60); break;
    case Bubble::Served: picture = 0x87; break;
    case Bubble::Verdict: picture = int16_t(verdict()); break;
    case Bubble::Empty: picture = -1; break;
    case Bubble::NoIngredients: complaint(0x79); break;
    case Bubble::Fading: break;
    case Bubble::SawGangster: complaint(0x64); break;
    case Bubble::Unused0d: complaint(0x12); break;
    case Bubble::Unused0e: complaint(0x11); break;
    case Bubble::NoChair: complaint(0x6c); break;
    case Bubble::FetchesStock: picture = 0x2b; break;
    case Bubble::OnThePhone: picture = 0x2a; break;
    case Bubble::OffDuty: complaint(0x7a); break;
    case Bubble::Dismissed: picture = 0x7b; break;
    case Bubble::Disgusted: complaint(0x61); break;
    case Bubble::CarriesParcel: picture = 0x2f; break;
    case Bubble::PizzaIsComing: picture = 0x10; break;
    case Bubble::HygieneOfficial: picture = 0x7f; break;
    case Bubble::TradeOfficial: picture = 0x7d; break;
    case Bubble::HygieneOfficialInside: picture = 0x82; break;
    case Bubble::LabourOfficialInside: picture = 0x81; break;
    case Bubble::TradeOfficialInside: picture = 0x80; break;
    case Bubble::Abducted: picture = 0x86; break;
    case Bubble::Frightened: picture = 0x62; break;
    case Bubble::TooCold: picture = 0x6a; break;
    case Bubble::Unused20: picture = 0x63; break;
    case Bubble::InTraining: picture = 0x76; break;
    case Bubble::CarriesBomb: picture = 0x18; break;
    case Bubble::ClosingSoon: complaint(0x9a); break;
    case Bubble::Exhausted: picture = 0x75; break;
    case Bubble::OnLeave: picture = 0x78; break;
    case Bubble::Unmotivated: picture = 0x74; break;
    case Bubble::InTreatment: picture = 0x77; break;
    }
}
void Person::show_bubble_picture(int picture) {
    if (figure()) figure()->bubble() = int16_t(picture);
}
void Person::show_on_screen() {
    if (!map() || !figure() || !figure()->animations()) return;
    const Point p = position();
    const Point corner = map()->corner_of_view({p.x + kFeet.x, p.y + kFeet.y});
    people_ports().move_view(*map(), corner);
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
    auto& ports = people_ports();
    // The original deletes the figure without a lock, while the thread that draws the map may just go through all of them.
    const Locked lock(game().figures_lock());
    if (!figure()) return false;
    Figure& s = *figure();
    const bool was_on_map = map()->remove_figure(s);
    if (s.animations()) s.animations()->remove(s.animation());
    ports.bubbles().remove(s.person());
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
    people_ports().redraw(r);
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
