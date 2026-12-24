#pragma once
#include "sim/account.h"
#include "sim/building.h"
#include "sim/game.h"
#include "sim/list.h"
#include "sim/map.h"
#include "sim/object.h"

namespace pc2::sim {
struct Pizza;
constexpr int kAll = -1;            // instead of a guest type, a day, a three-hour slot, a kind of money ...
constexpr int kSlots = 8;           // of three hours each: the day in all statistics

// The staff list: who works from which three-hour slot on, for three slots.
struct Shift { Ptr<Employee> employee; int32_t slot; };

// What happened within three hours. Arrays over jobs have the order of Job.
struct SlotReport {
    int32_t pressure;               // sum of Restaurant::staff_pressure over all steps
    int16_t guests, guests_by_type[kGuestTypes], unknown16, sold_out, no_seat, closed, no_menu;
    int16_t idle[4], present[4];    // steps
    int16_t steps;
    uint8_t complete, unused;
};
static_assert(sizeof(SlotReport) == 0x34);

// A pile of ingredients in the store room.
struct Stock {
    int32_t grams;
    int32_t freshness;              // tenths of a percent
    int32_t fresh_when_bought, unknown_c;
    float price;                    // factor on the price of the ingredients
    int32_t column, row;
    int32_t delivered;
};
static_assert(sizeof(Stock) == 0x20);

struct Restaurant : Object {
    char* name() { return &field<char>(0x04); }
    int32_t& warnings() { return field<int32_t>(0x28); }
    int32_t& pending_change() { return field<int32_t>(0x2c); }
    int32_t& company() { return field<int32_t>(0x30); }
    int32_t& city() { return field<int32_t>(0x34); }
    int32_t& size() { return field<int32_t>(0x38); }            // 0..2
    int32_t& number() { return field<int32_t>(0x3c); }          // within the company
    int32_t& opened_on() { return field<int32_t>(0x40); }
    // [guest type][slot]; one row and one column more than used
    using GuestTable = int32_t[9][9];
    using MoneyTable = float[9][9];
    GuestTable& guests_today() { return field<GuestTable>(0x44); }
    GuestTable& guests_yesterday() { return field<GuestTable>(0x188); }
    MoneyTable& sales_today() { return field<MoneyTable>(0x2cc); }
    MoneyTable& sales_yesterday() { return field<MoneyTable>(0x410); }
    static constexpr int kChartDays = 100;
    using GuestChart = int32_t[9][kChartDays];
    GuestChart& guests_by_day() { return field<GuestChart>(0x554); }
    int32_t* guests_lost() { return &field<int32_t>(0x1364); }  // today to other companies, by type
    // [statistic][today, yesterday][slot]
    enum Statistic { Served = 0, NoSeat = 1, KitchenLoad = 2, ServiceLoad = 3, kStatistics };
    using Statistics = int32_t[kStatistics][2][9];
    Statistics& statistics() { return field<Statistics>(0x1388); }
    int32_t& price_percent() { return field<int32_t>(0x14a8); }
    int32_t& price_extra() { return field<int32_t>(0x14ac); }
    int32_t& rent() { return field<int32_t>(0x14b0); }          // for a day
    int32_t& stars() { return field<int32_t>(0x14b4); }         // 0..5
    int32_t& hours_with_vermin() { return field<int32_t>(0x14b8); }
    int32_t& hours_with_victims() { return field<int32_t>(0x14bc); }
    // The manager's orders.
    int32_t& haggling() { return field<int32_t>(0x14c0); }
    Ptr<Employee>& manager() { return field<Ptr<Employee>>(0x14c4); }
    int32_t& least_freshness() { return field<int32_t>(0x14c8); }   // percent; stock below it is replaced
    int32_t& least_condition() { return field<int32_t>(0x14cc); }   // furniture below it is repaired
    int32_t& courtesy() { return field<int32_t>(0x14d0); }
    int32_t& staff_pressure() { return field<int32_t>(0x14d4); }
    int32_t& music() { return field<int32_t>(0x14d8); }         // 0..8, -1: silence
    Ptr<Pizza>& own_pizza() { return field<Ptr<Pizza>>(0x14dc); }
    Ptr<Map>& map() { return field<Ptr<Map>>(0x14e0); }
    List& accounts() { return field<List>(0x14e4); }
    List& staff() { return field<List>(0x1500); }
    SlotReport* reports() { return &field<SlotReport>(0x151c); }    // [kSlots], of the last day
    SlotReport& report() { return field<SlotReport>(0x16bc); }      // of the running slot
    Ptr<Building>& building() { return field<Ptr<Building>>(0x16f0); }
    uint8_t& closed() { return field<uint8_t>(0x16f5); }        // for rebuilding
    List& furniture() { return field<List>(0x16f8); }
    int32_t& menu_rated() { return field<int32_t>(0x1714); }    // menu_ratings and price_ratings are up to date
    int32_t& room_rated() { return field<int32_t>(0x1718); }    // the ratings of the furniture are
    List& orders() { return field<List>(0x1728); }              // ids of guests whose pizza has to be baked
    List& meals() { return field<List>(0x1744); }               // ids of guests whose pizza is ready
    List& replacements() { return field<List>(0x1760); }        // the same after a complaint
    // Ratings by guest type.
    int32_t* menu_ratings() { return &field<int32_t>(0x177c); }
    int32_t* price_ratings() { return &field<int32_t>(0x179c); }
    int32_t* staff_ratings() { return &field<int32_t>(0x17bc); }
    int32_t* style_ratings() { return &field<int32_t>(0x17dc); }
    int32_t* layout_ratings() { return &field<int32_t>(0x17fc); }
    int32_t* comfort_ratings() { return &field<int32_t>(0x181c); }
    // Measures of the furniture.
    int32_t* style_shares() { return &field<int32_t>(0x183c); } // [kStyles], percent
    int32_t& uniformity() { return field<int32_t>(0x1850); }
    int32_t& style_purity() { return field<int32_t>(0x1854); }
    int32_t& fullness() { return field<int32_t>(0x1858); }
    int32_t& evenness() { return field<int32_t>(0x185c); }
    int32_t& free_sides() { return field<int32_t>(0x1860); }    // of a chair, 0..8
    int32_t& chairs_per_table() { return field<int32_t>(0x1864); }
    int32_t& decoration() { return field<int32_t>(0x1868); }
    int32_t& extras() { return field<int32_t>(0x186c); }
    int32_t& oven_grade() { return field<int32_t>(0x1870); }
    int32_t& layout_faults() { return field<int32_t>(0x1878); }
    int32_t& victims() { return field<int32_t>(0x187c); }       // of attacks in the restaurant
    using GuestsBySex = int32_t[kGuestTypes][2];
    GuestsBySex& guests_by_sex() { return field<GuestsBySex>(0x1898); }     // since the opening
    using LostTo = int32_t[kGuestTypes][kCompanies];
    LostTo& guests_lost_to() { return field<LostTo>(0x18d8); }
    List& stocks() { return field<List>(0x1998); }
    List& litter() { return field<List>(0x19e0); }
    static constexpr int kBare = 4;
    int32_t& flooring() { return field<int32_t>(0x19fc); }      // kBare: none
    int32_t& walls() { return field<int32_t>(0x1a04); }         // kBare: none
    uint8_t* open_hours() { return &field<uint8_t>(0x1a08); }   // [24]: a cook is at work

    // Books: restaurant_accounts.cpp
    Account* account(int day);                                  // kAll: the last one
    double sales(int year, int day);
    double income(int kind, int year, int day);
    double expenses(int kind, int year, int day);
    double expense_group(int group, int day);
    double highest_expense_group();
    void earn(int kind, float amount, int day);
    bool spend(int kind, float amount, bool only_if_affordable, int day);
    int guests(int type, int day);                              // of the last hundred days
    int most_guests_of_a_day();
    int guests_of_yesterday(int type, int slot);
    int guests_of_today(int type, int slot);
    int most_guests_of_yesterday(int slot);
    double sales_of_yesterday(int type, int slot);
    double best_sales_of_yesterday();
    int lost_guests(int type);
    int statistic(int which, int slot, int day);                // day 0: today, 1: yesterday
    int highest_statistic();

    // Ratings, all 0..100 where nothing else is said: restaurant_ratings.cpp
    int rating(int type, bool with_advertising);                // of everything, as a guest sees it
    int menu_rating(int type);
    int price_rating(int type);
    int advertising_rating(int type, int32_t* exists);
    int staff_rating(int type);
    int room_rating(int type);
    int people_bonus(int type);                                 // for guards, celebrities and stars, against beggars and vermin
    int baking_rating(int unused, int type);
    int cleanliness();
    int condition();                                            // of the furniture
    int stock_level();
    int mean_motivation();
    int job_load(int job);                                      // in the last slot
    void rate_menu();
    void rate_staff();
    void rate_room();
    void rate_style();
    void rate_layout();
    void rate_comfort(int type, bool only_music);

    // Furniture: restaurant_furniture.cpp
    int temperature();
    bool is_cold();
    int heaters_needed();
    int count_furniture(uint32_t kind);
    int count_group(uint32_t group);
    int count_same(int type, int variant);
    void most_common(uint32_t kind, int32_t* type, int32_t* variant);
    Furniture* furniture_at(int column, int row);
    int mean_grade();                                           // of what guests see; 0..200
    int mean_condition(uint8_t kind);
    int mean_grade_of(uint8_t kind);
    int mean_oven_size(uint8_t kind);
    int baking_steps(FurnitureType&);
    void measure_styles();
    void measure_uniformity();
    void measure_style_purity();
    int measure_fullness(const FloorPlan&);                     // returns the cells of the room
    void measure_chairs(const FloorPlan&);
    void measure_evenness(int cells, const FloorPlan&);
    void measure_free_sides(const FloorPlan&);
    void measure_decoration();
    void measure_extras();
    void measure_ovens();
    void measure_faults(const FloorPlan&);
    int count_seats(const FloorPlan&);
    bool is_seat(int row, int column, Furniture& chair, const FloorPlan&);

    // Staff: restaurant_staff.cpp
    bool is_on_shift(Employee*, uint32_t slot);
    int count_staff(uint32_t job);                              // kAll: everybody
    double purchase_factor();
    int courtesy_bonus();
    double speed_factor();
    int pressure_effect();
};

// How the guests would like a single employee.
void rate_employee(Employee&, int32_t (&ratings)[kGuestTypes]);
// Sides and corners of a chair, given by its top left cell, that are open for two cells or belong to a table: 0..8.
int count_free_sides(int row, int column, const FloorPlan&);
// Points for long rows: chairs side by side, and large blocks of tables.
int count_crowding(const FloorPlan&);

// Functions of the original outside this part, until they are native.
class RestaurantPorts {
public:
    enum class Notice { Money };
    virtual Game& game() = 0;
    virtual void notify(Notice) = 0;                            // redraws a view that is open
    virtual void show_money(int64_t before, int64_t change) = 0;
    virtual void mission_income(int32_t amount) = 0;
    virtual void left_debt(Company&) = 0;

    virtual double accepted_price(City&, int type) = 0;
    virtual int count_pizzas(Company&) = 0;                     // on the menu of all its restaurants
    virtual Pizza* pizza(Company&, int) = 0;
    virtual double pizza_price(Pizza&, Restaurant&) = 0;
    virtual int pizza_rating(Pizza&, Restaurant&, int type, float price) = 0;
    virtual void* campaign(Company&, int restaurant) = 0;       // nullptr when none is running
    virtual int campaign_rating(void* campaign, int company, int type) = 0;
    virtual int count_people(Building&, int kind) = 0;
    virtual int outside_temperature(City&) = 0;
    virtual void draw_floor_plan(Map&, FloorPlan&) = 0;         // the plan has to be empty
    virtual void plan_to_map(Map&, int column, int row, int& map_column, int& map_row) = 0;
    virtual int direction_of(Furniture&, int graphic) = 0;      // -1: this is not one of its pictures

    virtual int skill(Employee&) = 0;                           // with age and other influences
    virtual int speed(Employee&) = 0;
    virtual int health(Employee&) = 0;
    virtual int ability(Employee&) = 0;                         // all of them
protected:
    ~RestaurantPorts() = default;
};
void set_restaurant_ports(RestaurantPorts&);
RestaurantPorts& restaurant_ports();
} // namespace pc2::sim
