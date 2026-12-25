#pragma once
#include "sim/city.h"
#include "sim/employee.h"
#include "sim/person.h"
#include "sim/restaurant.h"
#include "sim/settings.h"

namespace pc2::sim {
struct AdCampaign;
struct Building;
struct Company;
struct FurnitureType;
struct Player;
struct Recipe;
struct Rivals;
struct Warehouse;

enum class CompanyExpense : int32_t { WarehouseRent = 0, Building = 2, Headquarters = 3, Planning = 9, Mayor = 20, Crime = 23 };
enum class RestaurantExpense : int32_t { Rent = 1, Building = 2, Furniture = 4, Planning = 9 };
constexpr Work kAtOnce = Work(6);    // another use of a building without any building work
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
    virtual void create(AdCampaign*, int32_t kind) = 0;
    virtual void stop(Company&, AdCampaign&) = 0;
    virtual void set_running(AdCampaign&, bool, int32_t company) = 0;
    virtual int32_t effect(AdCampaign&, int32_t company) = 0;          // on all groups of guests, 0..100
    virtual AdCampaign* poster_on(Company&, Building&) = 0;
    virtual void show_poster(City&, Building&, Company&) = 0;

    // Restaurants and their rooms
    virtual void change_now(Restaurant&) = 0;                           // it waits for that, and all guests have left
    virtual FurnitureType* furniture_of(int32_t sprite) = 0;            // null: no furniture
    virtual double furniture_price(FurnitureType&, Player& buyer) = 0;
    virtual void destroy_warehouse(Warehouse&) = 0;

    // The city
    virtual void start_work(City&, Building&, Work, int32_t company, int32_t type, int32_t sprite) = 0;    // type and sprite -1: as they are
    virtual int32_t position_of(City&, Building&) = 0;
    virtual int32_t guests_near(City&, Building&, int32_t radius) = 0;
    virtual void guests_by_day(City&, Building&, int32_t (&)[kGuestGroups][kSlots]) = 0;
    virtual int32_t radius(Building&) = 0;                              // of the influence, -1: none
    virtual void set_owner(City&, Building&, int32_t company) = 0;
    virtual int32_t best_sponsor(City&) = 0;                            // of the mayor: a company or -1
    virtual void donate_to_mayor(City&, int32_t company, uint32_t amount) = 0;
    virtual Supplier& supplier(City&, int32_t) = 0;

    // People
    virtual int32_t count_unemployed(Role) = 0;
    virtual Person* find_unemployed(Role) = 0;                          // these three: in the street
    virtual Person* find_free(Role) = 0;
    virtual Person* find_official(int32_t office) = 0;
    virtual int32_t on_the_way(Job, Role, Building&, int32_t company) = 0;  // company -1: of anybody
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
