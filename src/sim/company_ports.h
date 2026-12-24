#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include "sim/advertising.h"
#include "sim/person.h"
#include "sim/statement.h"
#include "sim/stream.h"

namespace pc2::sim {
struct Building;
struct City;
struct Company;
struct FurnitureType;
struct List;
struct Recipe;
struct Restaurant;
struct Warehouse;

enum class Text { Blank, Overdrawn, OverdrawnWarning, OverdrawnLastWarning, Attack, Annoyances };
enum class Window { Main, Info };
enum class Notice { MoneyChanged, MenuChanged, SupplyChanged, CompanyChanged, OwnCompanyChanged };

// What companies need from parts of the game that are not native yet. A quarter, year or category may be kAny.
class CompanyPorts {
public:
    virtual void destroy(void* object) = 0;                             // of any class of the original; nullptr is allowed
    virtual int save_version() = 0;                                     // of the game that is being loaded
    virtual uint32_t start_year() = 0;

    // Restaurants
    virtual void pay(Restaurant*, Expense, float amount) = 0;
    virtual double sales(Restaurant*, int32_t year, int32_t quarter) = 0;       // income of all dishes
    virtual double income(Restaurant*, int32_t category, int32_t year, int32_t quarter) = 0;
    virtual double expenses(Restaurant*, int32_t category, int32_t year, int32_t quarter) = 0;
    virtual int32_t staff_rating(Restaurant*, int32_t group) = 0;               // percent
    virtual int32_t furniture_rating(Restaurant*, int32_t group) = 0;
    virtual int32_t menu_rating(Restaurant*, int32_t group) = 0;
    virtual int32_t overall_rating(Restaurant*, int32_t group) = 0;
    virtual int32_t guests(Restaurant*, int32_t group, int32_t time) = 0;
    virtual int32_t guests_last_quarter(Restaurant*) = 0;
    virtual int32_t guests_in_quarter(Restaurant*, int32_t group, int32_t quarter) = 0;
    virtual int32_t lured_guests(Restaurant*) = 0;
    virtual int32_t most_guests(Restaurant*, int32_t time) = 0;
    virtual int32_t most_guests_in_a_quarter(Restaurant*) = 0;
    virtual double sales_to(Restaurant*, int32_t group, int32_t time) = 0;
    virtual double most_sales(Restaurant*) = 0;
    virtual double fixed_costs(Restaurant*, int32_t kind, int32_t quarter) = 0;
    virtual double most_fixed_costs(Restaurant*) = 0;
    virtual int32_t use_of_capacity(Restaurant*, int32_t kind, int32_t time) = 0;
    virtual int32_t most_use_of_capacity(Restaurant*) = 0;
    virtual int32_t workers(Restaurant*, uint32_t profession) = 0;
    virtual int32_t ability(Object* worker) = 0;
    virtual int32_t motivation(Object* worker) = 0;
    virtual void dismiss_manager(Restaurant*) = 0;
    virtual void menu_changed(Restaurant*) = 0;
    virtual void work_hour(Restaurant*, int32_t hour) = 0;
    virtual void close_quarter(Restaurant*, bool year_ends) = 0;
    virtual void load(Restaurant*, Reader&, Company*) = 0;
    virtual void save(Restaurant*, Writer&) = 0;

    // Warehouses
    virtual bool supplies(Warehouse*, int32_t restaurant) = 0;
    virtual void start_supply(Warehouse*, int32_t restaurant) = 0;
    virtual void stop_supply(Warehouse*, Restaurant*) = 0;
    virtual void work_hour(Warehouse*, int32_t hour) = 0;
    virtual void close_quarter(Warehouse*) = 0;
    virtual void load(Warehouse*, Reader&) = 0;
    virtual void save(Warehouse*, Writer&) = 0;

    // Advertising
    virtual void create_advertising(Advertising*, Advertising::Kind) = 0;
    virtual void set_running(Advertising*, bool, int32_t company) = 0;
    virtual int32_t effect_on_group(Advertising*, int32_t company, int32_t group) = 0;
    virtual void send_advertiser_home(Restaurant*) = 0;
    virtual void warn_of_bad_advertising() = 0;                                 // unless that message is open
    virtual void load(Advertising*, Reader&) = 0;
    virtual void save(Advertising*, Writer&) = 0;

    // Recipes. groups: eight flags, or nullptr for all guests
    virtual void create_recipe(Recipe*) = 0;
    virtual void invent_recipe(Recipe*, int32_t company, int32_t group, int32_t city, int32_t variant) = 0;
    virtual void forget_recipe(Recipe*) = 0;                                    // in the pages that show it
    virtual int32_t rating(Recipe*, int32_t group) = 0;
    virtual int32_t sold(Recipe*, int32_t quarter) = 0;
    virtual double earned(Recipe*, int32_t quarter, int32_t group) = 0;
    virtual int32_t most_sold_in_a_quarter(Recipe*, const uint8_t* groups) = 0;
    virtual double most_earned_in_a_quarter(Recipe*, const uint8_t* groups) = 0;
    virtual const char* contest_name(int32_t group) = 0;
    virtual void load(Recipe*, Reader&) = 0;
    virtual void save(Recipe*, Writer&) = 0;

    // Persons
    virtual bool is_gone(Person*) = 0;                                          // for example in prison
    virtual void dress(Person*) = 0;                                            // for the level of training
    virtual void move_to(Person*, Building* home) = 0;                          // lives and goes there
    virtual void live_in(Person*, Building* home) = 0;
    virtual void live_somewhere(Person*) = 0;
    virtual void send_home(Person*) = 0;
    virtual void set_task(Person*, Task) = 0;
    virtual void stop_task(Person*) = 0;
    virtual void send_to_demand(Person*, Restaurant*) = 0;
    virtual void send_everybody_out(Building*) = 0;

    // City and map
    virtual Building* building_at(City&, int32_t place) = 0;
    virtual List* buildings_of(City&, int32_t kind) = 0;                        // a new list
    virtual int32_t x_of(Building*) = 0;
    virtual int32_t y_of(Building*) = 0;
    virtual int32_t mayor(City&) = 0;                                           // number of the company that has the mayor in its pocket
    virtual void make_favourite(City&, int32_t group, int32_t ingredient) = 0;
    virtual void redraw(City&, Building*) = 0;
    virtual void paint_poster(City&, bool on, Building*, Company*) = 0;
    virtual void set_up_in(City&, Company*) = 0;
    virtual void give_up_headquarters(City&, Building*, bool for_good) = 0;

    // Computer players, missions and campaign
    virtual void move_reserve_to_cash(Company*) = 0;
    virtual void give_up(Company*) = 0;
    virtual void invent_missing_recipe(int32_t player) = 0;
    virtual void choose_menu(int32_t player) = 0;
    virtual void count_income_for_missions(int32_t amount) = 0;
    virtual void count_quarter_for_campaign() = 0;
    virtual void count_protection_for_campaign(int32_t amount) = 0;
    virtual void lose_campaign() = 0;
    virtual void end_own_game() = 0;

    // Tables and files
    virtual void read_data_file(const char* name, const std::function<void(Reader&)>&) = 0;
    virtual const char* ingredient_name(int32_t number) = 0;                    // from 0
    virtual const char* furniture_name(int32_t record) = 0;
    virtual const std::byte* furniture_records() = 0;                           // see FurnitureType
    virtual Ptr<FurnitureType>* furniture_by_sprite() = 0;

    // Around the game
    virtual void lock_game() = 0;
    virtual void unlock_game() = 0;
    virtual const char* text(Text) = 0;
    virtual const char* task_name(Task) = 0;                                    // nullptr: has none
    virtual void message(Text title, Text) = 0;
    virtual void notify(Window, Notice) = 0;                                    // nothing when the window is closed
    virtual void show_payment(double cash_before, float amount) = 0;            // the money counts down
    virtual void show_income(double cash_before, float amount) = 0;
protected:
    ~CompanyPorts() = default;
};
CompanyPorts& company_ports();
void set_company_ports(CompanyPorts&);
} // namespace pc2::sim
