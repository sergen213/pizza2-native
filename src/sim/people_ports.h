#pragma once
#include "sim/game.h"
#include "sim/person.h"
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/furniture.h"
#include "sim/lock.h"
#include "sim/ingredient.h"
#include "sim/new_list.h"
#include "sim/player.h"
#include "sim/recipe.h"
#include "sim/restaurant.h"
#include "sim/warehouse.h"

namespace pc2::sim {
// Noises in the restaurant that the player looks at.
enum class Sound : int32_t {
    FireBomb = 0x1c, SeatBreaks = 0x1d, ThingBreaks = 0x1e, Death = 0x1f, HitMedium = 0x20, Gnawing = 0x21, Cockroach = 0x22, HitHeavy = 0x23, Smashing = 0x24,
    Scream26 = 0x26, Scream27 = 0x27, HitByThug = 0x28, HitLight = 0x29, Harassing = 0x2a, Graffiti = 0x2b, Rat = 0x2c, StinkBomb = 0x2d,
    GangsterDies = 0x2e, Cleaning = 0x2f, StockDelivered = 0x30, PlateOnTable = 0x31, Cooking = 0x32, Spraying = 0x33,
};
enum class CitySound : int32_t { Explosion = 0x1b, HitMedium = 0x20, HitHeavy = 0x23, HitByThug = 0x28, HitLight = 0x29 };

// Things that the player's current task or a goal of the mission may wait for.
enum class TaskEvent : int32_t {
    CourierDone = 3, PunkAtWork = 4, CockroachesReleased = 5, CelebrityServed = 7, GangsterBack = 8, FireBombPlaced = 9, EmployeeAbducted = 0x0a, StreetFightWon = 0x0b,
    CelebrityHappy = 0x12, PizzaServed = 0x15, PizzaRated = 0x16, DeliveryPaid = 0x19, GuestSatisfied = 0x1d, CompetitorBeaten = 0x22, GuestLost = 0x23,
};

// What an explosion does to the building it hides.
enum class Blast : int32_t { Ruin = 1, Headquarters = 2, Warehouse = 3 };

// Windows that show something about people and have to be told when it changes.
enum class WindowNews { PersonGone, RestaurantRated, HeadquartersChanged, WarehouseGone };

// What people need from parts of the game that are not native yet. The names say what the original functions do as far as that
// matters here.
class PeoplePorts {
public:
    virtual uint32_t game_ms() = 0;

    // Figures and maps
    virtual AnimationSet& bubbles() = 0;
    virtual void redraw(const Rect&) = 0;                           // on the screen
    virtual bool is_reachable(Map&, Node* from, Node* to) = 0;

    // Restaurants
    virtual int chair_direction(int32_t object, Furniture&) = 0;            // -1 when unknown

    // Staff, companies, gangsters
    virtual void call_off_attacks(Building&, bool all, Person& except) = 0;
    virtual void add_person(Person&) = 0;
    virtual Person& create_gangster(Role, int32_t city) = 0;                // with a name, but not in the lists
    virtual float stock_price(Company*, City&) = 0;

    // What the player hears and reads
    virtual void play(Restaurant&, Sound) = 0;
    virtual void play(CitySound, bool only_when_city_is_shown) = 0;
    virtual void play_doorbell(Restaurant*) = 0;
    virtual void say(int speaker, int sentence) = 0;
    virtual void say(Restaurant*, Role, int sentence) = 0;                  // only when the restaurant is shown
    virtual void report_ambush(Building&) = 0;                              // once for each fight
    virtual void report_explosion(Building&) = 0;
    virtual void task_event(TaskEvent, int a = -1, int b = -1) = 0;
    virtual void task_note(TaskEvent, int value) = 0;
    virtual void task_failed_below(TaskEvent, int value) = 0;
    virtual bool notify(WindowNews) = 0;                                    // false: the window is not open
protected:
    ~PeoplePorts() = default;
};
void set_people_ports(PeoplePorts&);
PeoplePorts& people_ports();
inline Person* person(int32_t id) { return game().people().at<Person>(id); }
inline Person* visitor(Building& b, int32_t i) { return person(int32_t(b.visitors().find(i))); }

// Ways inside restaurants and beside the streets.
inline Node* footpath(Map& m, int32_t index) { return m.node(Graph::Footpaths, index); }
inline Node* footpath_at(Map& m, int32_t cell) { return footpath(m, m.cell(cell)->state->node); }
inline Cell* cell_under(Map& m, Point on_map) { return m.cell_at(on_map.x, on_map.y, Map::From::Map); }
} // namespace pc2::sim
