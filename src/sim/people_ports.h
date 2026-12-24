#pragma once
#include "sim/game.h"
#include "sim/person.h"
#include "sim/recipe.h"

namespace pc2::sim {
// Noises in the restaurant that the player looks at.
enum class Sound : int32_t {
    FireBomb = 0x1c, SeatBreaks = 0x1d, ThingBreaks = 0x1e, Death = 0x1f, HitMedium = 0x20, Gnawing = 0x21, Cockroach = 0x22, HitHeavy = 0x23, Smashing = 0x24,
    Scream26 = 0x26, Scream27 = 0x27, HitByThug = 0x28, HitLight = 0x29, Harassing = 0x2a, StinkBomb = 0x2b, Rat = 0x2c, SmellBomb = 0x2d,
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
    virtual Game& game() = 0;
    virtual uint32_t game_ms() = 0;

    // Figures and maps
    virtual void create_sprite(Person&, bool inside, int32_t profession) = 0;
    virtual bool take_off_map(Map&, Sprite&) = 0;
    virtual void free_animation(AnimationSet&, int32_t animation) = 0;
    virtual AnimationSet& bubbles() = 0;
    virtual bool finish_pending_motion(Map&, Sprite&) = 0;                  // true while it still runs
    virtual void set_position(AnimationSet&, int32_t animation, Point) = 0;
    virtual void start_animation(AnimationSet&, int32_t animation, int32_t motion) = 0;
    virtual void start_animation_segment(AnimationSet&, int32_t animation, int32_t segment, bool only_this) = 0;
    virtual void stop_animation(AnimationSet&, int32_t animation) = 0;
    virtual void restart_animation_clock(AnimationSet&, int32_t animation) = 0;
    virtual void set_animation_speed(AnimationSet&, int32_t animation, double speed) = 0;
    virtual void redraw(const Sprite::Rect&) = 0;                           // on the screen
    virtual void redraw_table(Map&, Tile&) = 0;
    virtual bool start_way(Map&, Sprite&, Node* from, Node* to) = 0;
    virtual void advance(Map&, Sprite&, uint32_t now) = 0;
    virtual bool find_way(Map&, Node* from, Node* to, Sprite& found) = 0;   // fills the path of `found`
    virtual bool is_reachable(Map&, Node* from, Node* to) = 0;
    virtual void append_to_path(Sprite&, Node*) = 0;
    virtual void create_path(Sprite&) = 0;
    virtual void destroy_path(Sprite&) = 0;
    virtual Node* random_neighbour(Map&, Node* at, Node* not_back_to) = 0;
    virtual Node* random_tile(Map&, bool staff_areas) = 0;                  // where one can walk; without staff areas in the dining room only
    enum class Spot { Ground354 = 1, AtWall = 2 };
    virtual Node* random_spot(Map&, Spot) = 0;
    virtual Node* random_store_tile(Map&) = 0;
    virtual Node* entrance(Map&) = 0;
    virtual Node* exit(Map&) = 0;
    virtual Tile* neighbour(Map&, Tile&, int direction) = 0;                // nullptr outside
    virtual Tile* tile_at(Map&, int32_t x, int32_t y) = 0;                  // nullptr outside
    virtual Tile* tile_under(Map&, Point) = 0;
    virtual Tile* table_of_seat(Map&, Sprite&, int32_t seat) = 0;
    virtual Point centre(Map&, Tile&) = 0;
    virtual int distance(Map&, Node&, Node&) = 0;
    virtual void block_tiles(Map&, List& tiles, bool blocked) = 0;
    virtual void mark_walkable_nodes(Map&) = 0;
    virtual void unmark_nodes(Map&) = 0;
    struct Stand { Node* node; int32_t tile; int32_t direction; };
    virtual Stand random_furniture_to_destroy(Map&, Person&, Restaurant&) = 0;
    virtual int32_t* work_place(Map&, Restaurant&) = 0;                     // the tile of a free place for staff

    // Buildings and cities
    virtual Node* arrival_node(Building&) = 0;                              // one of the building's doors
    virtual void enter_list(Building&, Person&) = 0;
    virtual void leave_list(Building&, Person&, bool stays_there) = 0;
    virtual int count_inside(Building&, Role) = 0;
    virtual void show_phone(Building&, Map&) = 0;
    virtual void hide_phone(Building&, Map&) = 0;
    virtual void show_phone_progress(Building&, Map&, int step) = 0;
    virtual Building* random_building(City&, BuildingType) = 0;
    virtual int count_buildings(City&, BuildingType) = 0;
    virtual List* pizzerias_near(City&, int group, Point) = 0;              // give the lists back with delete_list
    virtual List* phoning_buildings(City&) = 0;
    virtual void delete_list(List*) = 0;
    virtual Building* favourite(Person&, List& pizzerias) = 0;
    virtual Building* nearest_department_store(City&, Building& from) = 0;
    virtual Person& create_object(City&, Role, Restaurant&) = 0;            // a bomb or vermin
    virtual Person& create_guest(City&, int group, int sex) = 0;
    virtual void create_explosion(City&, Blast, Building&) = 0;
    virtual void make_ruin(City&, Building&) = 0;
    virtual void end_raid(City&, RaidResult, int number) = 0;
    virtual void alarm_police(City&, Restaurant&) = 0;
    virtual void hold_inspection(City&, int office, Restaurant&, Condition, int bribed_by) = 0;

    // Restaurants
    virtual bool is_open_in(Restaurant&, int minutes) = 0;
    virtual bool is_ruined(Restaurant&) = 0;
    virtual bool is_warm_enough_for(Restaurant&, int group) = 0;
    virtual void count_arrival(Restaurant&, int group) = 0;
    virtual void count_order(Restaurant&, int group, int sex) = 0;
    virtual int attraction(Restaurant&, int group) = 0;
    virtual int service(Restaurant&, int group) = 0;                        // these four 0..100
    virtual int ambience(Restaurant&, int group) = 0;
    virtual int food(Restaurant&, int group) = 0;
    virtual int adjustment(Restaurant&, int group) = 0;
    virtual void rate_music(Restaurant&, int group, bool only_music) = 0;   // result in a field of the restaurant
    virtual bool is_cold(Restaurant&) = 0;
    virtual double staff_factor(Restaurant&) = 0;
    virtual int cooking_time(Restaurant&, Employee&, int amount) = 0;       // seconds
    virtual void take_money(Restaurant&, int booking, float amount) = 0;
    virtual Furniture* reserve_chair(Restaurant&, Person&, int32_t& found) = 0;
    virtual Furniture* furniture_on(Restaurant&, int32_t x, int32_t y) = 0;
    virtual Furniture* furniture_on(Restaurant&, int32_t tile) = 0;
    virtual int chair_direction(int32_t object, Furniture&) = 0;            // -1 when unknown
    virtual bool is_seat(Furniture&) = 0;
    virtual void damage(Furniture&, uint8_t condition) = 0;
    virtual void chase_guests_from(Restaurant&, Furniture&) = 0;
    virtual void remove_furniture(Restaurant&, Furniture&) = 0;
    virtual Person* waiting_guest(Restaurant&, Person& waiter) = 0;
    virtual void order_to_cook(Restaurant&, Person&) = 0;
    virtual void order_to_serve(Restaurant&, Person&) = 0;
    virtual void order_to_deliver(Restaurant&, Person&) = 0;
    virtual Order* sale_to(Restaurant&, int32_t person) = 0;
    virtual void forget_sale(Restaurant&, Person&) = 0;
    virtual void add_sale(Restaurant&, Order&) = 0;
    virtual int sell(Restaurant&, Order&) = 0;                              // takes the ingredients; percent of a pizza, 0 = nothing left
    virtual int empty_stock_place(Restaurant&) = 0;                         // -1 = none
    virtual int random_full_stock(Restaurant&) = 0;                         // -1 = none
    virtual Node* node_before(Restaurant&, Stock&) = 0;
    virtual void unpack(Restaurant&, int32_t place) = 0;
    virtual void confiscate(Restaurant&, int32_t place) = 0;
    virtual int stock_level(Restaurant&) = 0;                               // percent
    virtual Node* next_dirt(Restaurant&, Node* from, int32_t& tile, int32_t& direction) = 0;
    virtual Object* dirt_on(Restaurant&, int32_t tile) = 0;
    virtual void remove_dirt(Restaurant&, Object&) = 0;
    virtual int count_vermin(Restaurant&) = 0;
    virtual Person* nearest_vermin(Restaurant&, Person&) = 0;
    virtual void exterminator_came(Restaurant&) = 0;
    virtual void exterminator_left(Restaurant&) = 0;
    virtual void send_all_out(Restaurant&, int reason) = 0;
    virtual void frighten_guests(Restaurant&, Bubble) = 0;
    virtual void stink_bomb_went_off(Restaurant&) = 0;
    virtual bool award_star(Restaurant&) = 0;                               // true: the mayor adds one
    virtual int count_suspects(Restaurant&, Job) = 0;
    virtual int count_guards(Restaurant&) = 0;
    virtual int count_waiting_gangsters(Restaurant&) = 0;
    virtual int count_policemen(Restaurant&) = 0;
    virtual int count_attackers(Restaurant&) = 0;
    virtual int leaving_costs(Restaurant&, Role) = 0;                       // motivation an employee loses

    // Pizzas
    virtual float price(Recipe&, Restaurant&) = 0;
    virtual int recipe_liking(Recipe&, Restaurant&, float price, int group) = 0;
    virtual int recipe_quality(Recipe&, Restaurant&, int group) = 0;
    virtual int taste(Recipe&, int group) = 0;
    virtual int recipes_offered(Company&) = 0;
    virtual Recipe* offered_recipe(Company&, int number) = 0;
    struct Liking { int32_t trend, taste; };
    virtual Liking ingredient_liking(City&, int group, Ingredient&) = 0;
    virtual int group_opinion(City&, int group, Ingredient&) = 0;

    // Staff, companies, gangsters
    virtual int speed(Employee&) = 0;
    virtual int fitness(Employee&) = 0;
    virtual int ability(Employee&) = 0;
    virtual void set_motivation(Employee&, int) = 0;
    virtual void set_fitness(Employee&, int) = 0;
    virtual bool is_on_leave(Employee&) = 0;
    virtual bool is_ill(Employee&) = 0;
    virtual bool is_in_training(Employee&) = 0;
    virtual int gangster_limit(Company&, Role) = 0;
    virtual int count_gangsters(Company&, Role) = 0;
    virtual void enlist(Company&, int32_t person, Role) = 0;
    virtual void dismiss(Company&, int32_t person) = 0;
    virtual void strike_off(Company&, int32_t person) = 0;                  // he is dead
    virtual int weapon_value(Company&, Role, int what) = 0;                 // 0 smashing, 1 damage, 2 protection
    virtual void clear_grudge(Company&, int against, int own) = 0;
    virtual int count_people(Job, Role, Building*, int company) = 0;        // of a kind on their way to or in a building
    virtual void call_off_attacks(Building&, bool all, Person& except) = 0;
    virtual void add_person(Person&) = 0;
    virtual Person& create_gangster(Role, int32_t city) = 0;                // with a name, but not in the lists
    virtual void change_wariness(int company, int amount) = 0;              // of a computer player
    virtual void change_wariness_of_player(int player, int amount) = 0;
    virtual void abducted(Restaurant&, Person&) = 0;
    virtual void destroy_warehouse(Warehouse&) = 0;
    virtual void destroy_headquarters(Company&) = 0;
    virtual Warehouse* warehouse_in(Company&, Building&) = 0;
    virtual Warehouse* supplier_of(Company&, Restaurant&) = 0;
    virtual Stock* take_from(Warehouse&, int32_t supplier_key) = 0;  // nullptr when empty; free with Host::release
    virtual float stock_price(Company*, City&) = 0;
    virtual void restock(Warehouse&) = 0;

    // What the player hears and reads
    virtual void play(Restaurant&, Sound) = 0;
    virtual void play(CitySound, bool only_when_city_is_shown) = 0;
    virtual void play_doorbell(Restaurant*) = 0;
    virtual void say(int speaker, int sentence) = 0;
    virtual void say(Restaurant*, Role, int sentence) = 0;                  // only when the restaurant is shown
    virtual void report_ambush(Building&) = 0;                              // once for each fight
    virtual void report_explosion(Building&) = 0;
    virtual void start_countdown(Person&, Countdown) = 0;
    virtual void task_event(TaskEvent, int a = -1, int b = -1) = 0;
    virtual void task_note(TaskEvent, int value) = 0;
    virtual void task_failed_below(TaskEvent, int value) = 0;
    virtual void goal_progress(int goal) = 0;
    virtual void set_goal(int goal, int value) = 0;
    virtual void mission_finished() = 0;
    virtual bool notify(WindowNews) = 0;                                    // false: the window is not open
protected:
    ~PeoplePorts() = default;
};
void set_people_ports(PeoplePorts&);
PeoplePorts& people_ports();
inline Game& game() { return people_ports().game(); }
inline Person* person(int32_t id) { return game().people().at<Person>(id); }
inline Person* visitor(Building& b, int32_t i) { return person(int32_t(b.visitors().find(i))); }
} // namespace pc2::sim
