#include "sim/person.h"
#include <algorithm>
#include <cmath>
#include <iterator>
#include "sim/host.h"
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

Animation* Sprite::state() { return animation() < 0 || animation() >= set()->capacity() ? nullptr : &set()->animations()[animation()]; }
Point Sprite::position() {
    const Animation* const a = state();
    return a && a->sequence != Animation::kFree ? Point{int32_t(a->x), int32_t(a->y)} : Point{};
}

bool Person::fears_gangsters() { return is(Role::Yuppie) || is(Role::BigShot) || is_special_guest(); }

// ---- state -------------------------------------------------------------------------------------------------------
void Person::set_state(State s) {
    const Locked lock(*game().figures_lock());
    state() = s;
    if (s != State::DeadVermin && s != State::Gone) return;
    remove_sprite();
    map() = nullptr;
}
void Person::set_job(Job j) {
    const Locked lock(*game().figures_lock());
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
    if (!sprite()) return;
    bubble() = b;
    int16_t& picture = sprite()->bubble();
    // Complaints vanish after a while, whatever they are about.
    const auto complaint = [&](int16_t p) { picture = p; bubble() = Bubble::Fading; };
    switch (b) {
    case Bubble::None:
        picture = -1;
        if (Employee* const e = game().employees().at<Employee>(employee()); e && hidden()) {
            auto& ports = people_ports();
            if (ports.is_on_leave(*e)) picture = 0x78;
            else if (ports.fitness(*e) < 20) picture = 0x75;
            else if (e->motivation() < 20) picture = 0x74;
            else if (ports.is_ill(*e)) picture = 0x76;
            else if (ports.is_in_training(*e)) picture = 0x77;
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
    case Bubble::Unused13: picture = 0x7b; break;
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
    case Bubble::Ill: picture = 0x76; break;
    case Bubble::CarriesBomb: picture = 0x18; break;
    case Bubble::ClosingSoon: complaint(0x9a); break;
    case Bubble::Exhausted: picture = 0x75; break;
    case Bubble::OnLeave: picture = 0x78; break;
    case Bubble::Unmotivated: picture = 0x74; break;
    case Bubble::InTraining: picture = 0x77; break;
    }
}
void Person::show_bubble_picture(int picture) {
    if (sprite()) sprite()->bubble() = int16_t(picture);
}
void Person::clear_bubble_picture() { show_bubble_picture(-1); }
void Person::show_health() {
    if (sprite() && !is_dead()) sprite()->bubble() = bar(health());
}
void Person::show_strength() {
    if (!sprite()) return;
    Employee& e = *game().employees().at<Employee>(employee());
    const int ability = people_ports().ability(e);
    constexpr int16_t kProfessions[] = {0x2c, 0x2e, 0x2d, 0x2b};
    if (e.profession() < std::size(kProfessions)) sprite()->bubble() = kProfessions[e.profession()];
    sprite()->second_bubble() = bar(ability);
}

// ---- the figure ----------------------------------------------------------------------------------------------------
bool Person::remove_sprite() {
    if (!sprite()) return false;
    auto& ports = people_ports();
    Sprite& s = *sprite();
    const bool was_on_map = ports.take_off_map(*map(), s);
    if (s.set()) ports.free_animation(*s.set(), s.animation());
    ports.free_animation(ports.bubbles(), s.bubble_animation());
    ports.destroy_path(s);
    host().release(&s);
    sprite() = nullptr;
    return was_on_map;
}
void Person::place_at(Point p) {
    if (sprite()) people_ports().set_position(*sprite()->set(), sprite()->animation(), {p.x - kFeet.x, p.y - kFeet.y});
}
void Person::place_at(Node* n) {
    if (!sprite()) return;
    sprite()->node() = n;
    place_at(Point{n->x(), n->y()});
}
Point Person::position() { return sprite() ? sprite()->position() : Point{}; }
Point Person::map_position() {
    const Point p = position();
    return {p.x + map()->origin_x(), p.y + map()->origin_y()};
}
Tile* Person::tile() {
    if (!sprite()) return nullptr;
    const Point p = position();
    return people_ports().tile_under(*map(), sprite()->bubble_animation() == -1 ? Point{p.x + kFeet.x, p.y + kFeet.y} : map_position());
}
void Person::redraw() {
    const Locked lock(*game().figures_lock());
    if (!sprite()) return;
    Sprite::Rect& r = sprite()->drawn();
    r.left -= map()->scroll_x(); r.right -= map()->scroll_x();
    r.top -= map()->scroll_y(); r.bottom -= map()->scroll_y();
    people_ports().redraw(r);
}
void Person::set_gait(int32_t g) { if (sprite()) sprite()->gait() = g; }
int32_t Person::gait() { return sprite() ? sprite()->gait() : 0; }

// ---- motions ---------------------------------------------------------------------------------------------------------
void Person::start_motion(int32_t m) {
    if (m == kNoMotion || !sprite() || !sprite()->set()) return;
    people_ports().start_animation(*sprite()->set(), sprite()->animation(), m);
    sprite()->motion() = m;
}
// The original hands over the motion's number where the number of a segment is meant. It is above 15 for the exterminator, who is the
// only user, so nothing starts; but the motion is noted down.
void Person::start_last_part(int32_t m) {
    if (m == kNoMotion || !sprite() || !sprite()->set()) return;
    people_ports().start_animation_segment(*sprite()->set(), sprite()->animation(), m, true);
    sprite()->motion() = m;
}
void Person::stop_motion() {
    if (!sprite() || !sprite()->set()) return;
    people_ports().stop_animation(*sprite()->set(), sprite()->animation());
    sprite()->motion() = kNoMotion;
    if (!sprite()->path().count) sprite()->path_position() = -1;
}
void Person::set_speed(double skill) {
    if (sprite() && sprite()->set()) people_ports().set_animation_speed(*sprite()->set(), sprite()->animation(), skill * 0.01 + 0.6);
}
void Person::double_speed() {
    if (!sprite() || !sprite()->set()) return;
    const Animation* const a = sprite()->state();
    people_ports().set_animation_speed(*sprite()->set(), sprite()->animation(), a ? a->speed * 2 : 0);
}
void Person::halve_speed() {
    if (!sprite() || !sprite()->set()) return;
    const Animation* const a = sprite()->state();
    people_ports().set_animation_speed(*sprite()->set(), sprite()->animation(), a ? a->speed * 0.5 : 0);
}
bool Person::is_moving() {
    if (!sprite()) return false;
    if (sprite()->pending() != -1 && people_ports().finish_pending_motion(*map(), *sprite())) return true;
    const Animation* const a = sprite()->state();
    return a && a->running;
}
bool Person::is_walking() { return is_moving() && sprite()->path_position() != -1; }
void Person::restart_animation() {
    if (sprite() && sprite()->set()) people_ports().restart_animation_clock(*sprite()->set(), sprite()->animation());
}

// ---- geometry ------------------------------------------------------------------------------------------------------
// 1 is down the screen, 3 right, 5 up, 7 left.
int Person::direction_to(Point p) {
    if (!sprite()) return 0;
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
    if (!other.sprite() || !other.sprite()->set()) return 0;
    const Point p = other.position();
    return direction_to(Point{p.x + map()->origin_x(), p.y + map()->origin_y()});
}
bool Person::is_near(Person& other, int distance) {
    const Point a = position(), b = other.position();
    const int dx = b.x - a.x, dy = b.y - a.y;
    return dx * dx + dy * dy * 4 < distance * distance; // the view from above is half as high as wide
}
} // namespace pc2::sim
