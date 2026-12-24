#pragma once
#include "sim/city.h"
#include "sim/employee.h"
#include "sim/person.h"
#include "sim/restaurant.h"
#include "sim/settings.h"

namespace pc2::sim {
struct Advertising;
struct Building;
struct Cell;
struct Company;
struct Furniture;
struct FurnitureType;
struct Map;
struct Node;
struct Player;
struct Recipe;
struct Rivals;
struct Warehouse;

enum class CompanyExpense : int32_t { WarehouseRent = 0, Building = 2, Headquarters = 3, Planning = 9, Mayor = 20, Crime = 23 };
enum class RestaurantExpense : int32_t { Rent = 1, Building = 2, Furniture = 4, Planning = 9 };
// Somebody who works for the underworld or guards, in a company's list.
struct Hireling { int32_t person; Role role; };

// Functions of the original that computer players use, until they are native.
class RivalPorts {
public:
    virtual const GameSettings& settings() = 0;
    virtual int32_t start_cash_percent(int32_t company) = 0;            // of the company's profile
    virtual uint32_t now_ms() = 0;                                      // real time, and so are these two
    virtual void sleep(uint32_t ms) = 0;
    virtual bool program_ends() = 0;
    virtual void lock_game() = 0;
    virtual void unlock_game() = 0;

    // What the user sees and hears
    enum class News { ProtectionStarts, ProtectionEnds, ProtectionTaken };
    virtual void hint_warehouse() = 0;                                  // once: two restaurants, no warehouse
    virtual void cannot_furnish(Restaurant&) = 0;
    virtual void company_lost(Company&, bool own) = 0;
    virtual void protection_news(News, Company& other) = 0;
    virtual void protection_demanded(Company& by, int32_t price) = 0;
    virtual void employee_killed(Restaurant&, Person&) = 0;
    virtual void buildings_changed(bool city_map) = 0;                  // the open window of the city map, or the other one
    virtual bool city_map_is_open() = 0;
    virtual void guards_changed() = 0;
    virtual void shown_building_changed() = 0;
    virtual void choose_music() = 0;                                    // of the program, after the view or the restaurant's music changed
    virtual void sound_alarm() = 0;
    virtual void count_for_campaign(int32_t goal) = 0;                  // of the first player
    virtual void set_campaign_progress(int32_t goal, int32_t) = 0;

    // Companies
    virtual int32_t level(Company&) = 0;                                // of the headquarters, 0: none
    virtual bool pay(Company&, CompanyExpense, float amount, bool only_with_cover) = 0;
    virtual double profit_of_last_year(Company&) = 0;
    virtual int32_t add_restaurant(Company&, Restaurant&) = 0;          // returns its id
    virtual void go_bankrupt(Company&) = 0;
    virtual void hire(Company&, Person&, Role) = 0;
    virtual void dismiss(Company&, int32_t person) = 0;
    virtual int32_t available(Company&, Role) = 0;                      // not in prison or hospital
    virtual int32_t idle(Company&, Role) = 0;
    virtual Hireling* find_idle(Company&, Role) = 0;
    virtual Hireling* weakest_idle(Company&, Role) = 0;
    virtual int32_t most_staff(Company&, Role) = 0;
    virtual int32_t guards_of(Company&, Restaurant&) = 0;
    virtual Hireling* guard_of(Company&, Restaurant&, bool inside) = 0;
    virtual void buy_guard_training(Company&) = 0;
    virtual int32_t thug_training_price(Company&) = 0;                  // these two: -1: not possible now
    virtual int32_t gangster_training_price(Company&) = 0;
    virtual void train_thugs(Company&) = 0;
    virtual void train_gangsters(Company&) = 0;
    virtual void demand_protection(Company&, Restaurant&, int32_t price, Hireling&) = 0;
    virtual void start_protection(Company&, int32_t payer) = 0;
    virtual void end_protection(Company&, int32_t payer, int32_t ended_by) = 0;
    virtual void supply_from(Company&, Restaurant&, Warehouse&) = 0;
    virtual double ingredient_price(Company&, City&, Supplier&) = 0;    // factor

    // Recipes and advertising
    virtual int32_t recipes_on_menu(Company&) = 0;
    virtual Recipe* recipe_on_menu(Company&, int32_t position) = 0;
    virtual int32_t rarest_group(Company&, int32_t limit) = 0;
    virtual Recipe* best_unused_for(Company&, int32_t group) = 0;
    virtual void put_on_menu(Company&, Recipe&, bool) = 0;
    virtual bool uses(Company&, Recipe&) = 0;
    virtual void remove_recipe(Company&, Recipe&) = 0;
    virtual void forget_sales(Company&) = 0;
    virtual List* slow_sellers(Company&) = 0;                           // to be destroyed by the caller, like all lists here
    virtual void invent(Recipe*, int32_t company, int32_t group, int32_t city) = 0; // into new memory
    virtual void name_after_ingredient(Recipe&, int32_t company) = 0;
    virtual double profit_of(Recipe&, int32_t quarter) = 0;
    virtual void create(Advertising*, int32_t kind) = 0;
    virtual void stop(Company&, Advertising&) = 0;
    virtual void set_running(Advertising&, bool, int32_t company) = 0;
    virtual int32_t effect(Advertising&, int32_t company) = 0;          // on all groups of guests, 0..100
    virtual Advertising* poster_on(Company&, Building&) = 0;
    virtual void show_poster(City&, Building&, Company&) = 0;

    // Restaurants
    virtual void create(Restaurant*, int32_t size, int32_t company, int32_t city) = 0;
    virtual void invent_name(Restaurant&) = 0;
    virtual void move_into(Restaurant&, Building&) = 0;
    virtual void check_all(Restaurant&) = 0;
    virtual void check_equipment(Restaurant&) = 0;
    virtual void check_staff(Restaurant&) = 0;
    virtual void staff_changed(Restaurant&) = 0;
    virtual void update_speeds(Restaurant&) = 0;
    virtual bool spend(Restaurant&, RestaurantExpense, float amount, bool only_with_cover) = 0;
    virtual double income(Restaurant&, int32_t quarter) = 0;
    virtual double expenses(Restaurant&, int32_t quarter) = 0;
    virtual void request_change(Restaurant&, Restaurant::Change) = 0;
    virtual void forget_reports(Restaurant&) = 0;
    virtual void set_own_pizza(Restaurant&, Recipe&) = 0;
    virtual void repair_all(Restaurant&, int32_t below) = 0;
    virtual bool expel_killers(Restaurant&) = 0;                       // true: there were some
    virtual int32_t rating(Restaurant&, int32_t group) = 0;             // as a guest sees it, without advertising
    virtual int32_t cleanliness(Restaurant&) = 0;
    virtual int32_t count_vermin(Restaurant&) = 0;
    virtual int32_t count_guards(Restaurant&) = 0;
    virtual int32_t count_staff(Restaurant&, int32_t profession) = 0;   // -1: everybody
    virtual int32_t count_ovens(Restaurant&) = 0;
    virtual void hire(Restaurant&, Shift&, int32_t profession) = 0;
    virtual void dismiss(Restaurant&, Shift&) = 0;
    virtual void rate_room(Restaurant&) = 0;
    virtual int32_t count_nearby(Restaurant&) = 0;                      // fills Restaurant::rivals()

    virtual bool can_change_now(Restaurant&) = 0;                       // it waits for a change, and all guests have left
    virtual void change_now(Restaurant&) = 0;
    virtual void clear_room(Restaurant&) = 0;
    virtual void finish_furnishing(Restaurant&) = 0;
    virtual void remove_all_litter(Restaurant&) = 0;
    virtual void cover_floor(Restaurant&, int32_t style, int32_t wallpaper) = 0;
    virtual void cover_walls(Restaurant&, int32_t style) = 0;
    virtual int32_t heaters_needed(Restaurant&) = 0;

    // Rooms and furniture
    virtual Cell* cell(Map&, int32_t column, int32_t row) = 0;          // null outside
    virtual void put_sprite(Map&, Cell&, int32_t sprite, int32_t layer) = 0;
    virtual void build_footpaths(Map&, Restaurant&) = 0;
    virtual bool is_floor(int32_t sprite) = 0;                          // these four: ground sprites
    virtual bool is_kitchen(int32_t sprite) = 0;
    virtual bool is_stock(int32_t sprite) = 0;
    virtual bool is_for_guests(int32_t sprite) = 0;
    virtual FurnitureType* furniture_of(int32_t sprite) = 0;            // null: no furniture
    virtual double furniture_price(FurnitureType&, Player& buyer) = 0;
    virtual Furniture* create_furniture(void* memory, int32_t type, int32_t variant) = 0;

    // Warehouses
    virtual Warehouse* create_warehouse(void* memory) = 0;
    virtual void destroy_warehouse(Warehouse&) = 0;
    virtual void pay_rent(Warehouse&) = 0;
    virtual void choose_supplier(Warehouse&, int32_t supplier) = 0;
    virtual int32_t fill_level(Warehouse&) = 0;                         // percent
    virtual void name_after_city(Warehouse&, City&) = 0;

    // The city
    struct Quote { int32_t rent, price, has_station; };                 // rent and price 0: not to be had this way
    virtual Quote quote(City&, Building&, Work, int32_t company) = 0;
    virtual int32_t extension_cost(City&, Work, int32_t level) = 0;
    virtual void start_work(City&, Building&, Work, int32_t company, int32_t type, int32_t sprite) = 0;    // type and sprite -1: as they are
    virtual List* buildings_of(City&, int32_t type, bool for_sale) = 0; // type -1: all
    virtual List* empty_restaurants(City&) = 0;
    virtual int32_t count(City&, int32_t building_type) = 0;
    virtual int32_t position_of(City&, Building&) = 0;
    virtual int32_t guests_near(City&, Building&, int32_t radius) = 0;
    virtual void guests_by_day(City&, Building&, int32_t (&)[kGuestTypes][kSlots]) = 0;
    virtual int32_t x_of(Building&) = 0;
    virtual int32_t y_of(Building&) = 0;
    virtual bool is_empty_restaurant(Building&) = 0;
    virtual int32_t radius(Building&) = 0;                              // of the influence, -1: none
    virtual void set_owner(City&, Building&, int32_t company) = 0;
    virtual void map_changed(City&) = 0;
    virtual int32_t best_sponsor(City&) = 0;                            // of the mayor: a company or -1
    virtual void donate_to_mayor(City&, int32_t company, uint32_t amount) = 0;
    virtual Supplier& supplier(City&, int32_t) = 0;
    virtual void send_exterminators(City&, int32_t kind, Restaurant&) = 0;

    // Applicants and employees
    virtual int32_t count_applicants(City&) = 0;
    virtual Applicant* applicant(City&, int32_t position_or_id, int32_t* other) = 0;
    virtual Applicant* new_applicant(City&, int32_t profession) = 0;
    virtual bool remove_applicant(City&, Applicant&) = 0;
    virtual Person& person_of(Employee&) = 0;
    virtual int32_t ability(Employee&) = 0;
    virtual int32_t skill(Employee&) = 0;
    virtual int32_t health(Employee&) = 0;

    // People
    virtual int32_t count_unemployed(Role) = 0;
    virtual Person* find_unemployed(Role) = 0;                          // these three: in the street
    virtual Person* find_free(Role) = 0;
    virtual Person* find_official(int32_t office) = 0;
    virtual int32_t on_the_way(Job, Role, Building&, int32_t company) = 0;  // company -1: of anybody
    virtual int32_t count_visitors(Building&, Role) = 0;
    virtual Person* visitor(Building&, int32_t position) = 0;
    virtual bool is_being_abducted(Person&) = 0;
    virtual void set_job(Person&, Job) = 0;
    virtual void go_to(Person&, Errand, Building&) = 0;
    virtual void settle_in(Person&, Building&) = 0;
    virtual void send_official(Person&, Restaurant&, int32_t office, int32_t company) = 0;
    virtual void send_courier(Person&, Restaurant&, Job) = 0;
    virtual void send_armed(Person&, Restaurant&, Job) = 0;
    virtual void send_bomber(Person&, Building& headquarters) = 0;
    virtual void send(Person&, Restaurant&, Job) = 0;
protected:
    ~RivalPorts() = default;
};
void set_rival_ports(RivalPorts&);
RivalPorts& rival_ports();
} // namespace pc2::sim
