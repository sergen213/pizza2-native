// Moves all people and cars.
#include "sim/movement.h"
#include "sim/duties.h"
#include "sim/car.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/gui_window.h"
#include "sim/items.h"
#include "sim/meals.h"
#include "sim/person.h"
#include "sim/player.h"
#include "sim/program.h"
#include "sim/restaurant.h"
#include "sim/sound.h"

namespace pc2::sim {
namespace {
constexpr int32_t kPeopleMoved = -99'897;               // what an open page is told
}

void move_people(Game& g, int32_t phase) {
    const bool outside_too = phase == 0;
    const int32_t time_zone = g.three_hours();
    if (g.restarts_figures()) {
        for (Person* p : items<Person>(g.people())) if (p) p->restart_animation();
        g.restarts_figures() = 0;
    }
    for (int32_t i = 0, count = g.company_count(); i < count; ++i)
        for (Restaurant* r : items<Restaurant>(g.company(i)->restaurants())) if (r) r->add_pressure();
    for (int32_t i = g.people().live - 1; i >= 0; --i) {    // backwards, because some leave the game
        Person* const p = g.person(i);
        if (!p || !p->figure() || p->state() == State::Gone) continue;
        if (p->inside()) {
            guest_waits(*p, phase);
            step_inside(*p);
        } else if (outside_too) {
            if (p->has_plan()) step_guest_outside(*p, time_zone);
            else step_outside(*p);
        }
    }
    if (!outside_too) return;
    if (!program().settings.free_game)
        if (Player::Tasks& t = *g.player(0)->tasks(); !t.is_over()) program().sound->tell_tutorial(t.tutorial_step(), true, !program().game_is_left);
    // Another thread can close the page at the same time, so its place is read only once. MenuSystem::deliver() drops news to a closed window.
    if (gui::Window* const page = g.page().get(); !g.dialog() && page) page->notify(kPeopleMoved, gui::Note::Answer);
}
void move_cars(Game& g) {
    for (int32_t i = 0; i < g.cars().live; ++i)
        if (Car& c = *g.cars().at<Car>(i); !c.moves() && c.figure()->path_position() == Figure::kNoPath) c.drive_somewhere();
}
} // namespace pc2::sim
