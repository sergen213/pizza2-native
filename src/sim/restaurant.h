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

struct Box {                        // on the screen
    int left, top, right, bottom;
    bool contains(int x, int y) const { return x >= left && x <= right && y >= top && y <= bottom; }
};
struct Hit {
    enum Kind : uint8_t { Nothing = 0, PersonHit = 1, FurnitureHit = 3 } kind;
    uint8_t unused[3];
    Ptr<Object> what;
};
static_assert(sizeof(Hit) == 8);

class SaveStream {
public:
    virtual void read(void* to, uint32_t bytes) = 0;
    virtual void write(const void* from, uint32_t bytes) = 0;
    virtual int version() = 0;                                  // of the game that is loaded
protected:
    ~SaveStream() = default;
};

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
    int32_t fresh_when_bought;
    int32_t keeping;                // how slowly it ages
    float price;                    // factor on the price of the ingredients
    int32_t column, row;
    int32_t delivered;
};
static_assert(sizeof(Stock) == 0x20);

// What a guest ordered, for the kitchen and for the statistics of the pizza.
struct Order {
    Ptr<Pizza> pizza;               // nullptr after baking
    float price;
    int32_t guest_type, rating;
    int32_t guest;                  // id of the person
    int32_t count;                  // pizzas made; one guest stands for a hundred
    float profit, revenue;
    int32_t wanted, day, restaurant, sold_to_type;
};
static_assert(sizeof(Order) == 0x30);

struct Restaurant : Object {
    enum Warning : int32_t { StaffMissing = 0x02, EquipmentMissing = 0x04, PizzaMissing = 0x20 };
    enum Sign : int32_t { NoCook = 0x02, NoWaiter = 0x04, NoHelper = 0x08, NoEquipment = 0x10, NoPizza = 0x20, NoStock = 0x40, AllSigns = -1 }; // on the city map
    // Waits until all guests have left. A later one replaces those before it.
    enum Change : int32_t { NoChange = 0, Clear = 1, FurnishBySize = 2, Furnish = 3, FurnishAs = 4, Enlarge = 5, Hold = 6, BlowUp = 7 };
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
    int32_t& least_freshness() { return field<int32_t>(0x14c8); }   // percent; stock below it is thrown away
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
    float& furniture_money() { return field<float>(0x171c); }   // spent (below 0) or received while the user furnishes
    int32_t* furniture_moves() { return &field<int32_t>(0x1720); } // [2]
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
    int32_t& computer_plans() { return field<int32_t>(0x1894); }
    List& stocks() { return field<List>(0x1998); }
    List& served() { return field<List>(0x19c4); }              // Order
    List& litter() { return field<List>(0x19e0); }              // Furniture
    static constexpr int kBare = 4;
    int32_t& flooring() { return field<int32_t>(0x19fc); }      // kBare: none
    int32_t& walls() { return field<int32_t>(0x1a04); }         // kBare: none
    int32_t& wallpaper() { return field<int32_t>(0x1a00); }
    uint8_t* open_hours() { return &field<uint8_t>(0x1a08); }   // [24]: a cook is at work
    uint8_t& dark() { return field<uint8_t>(0x1a20); }
    int32_t& sold_out_told() { return field<int32_t>(0x1a24); } // guests were told that there are no ingredients
    Ptr<List>& rivals() { return field<Ptr<List>>(0x1a28); }    // or nullptr when not known yet
    // Orders for Change::FurnishAs.
    int32_t& furnish_style() { return field<int32_t>(0x1a2c); }
    int32_t& furnish_money() { return field<int32_t>(0x1a30); }
    int32_t& furnish_floor() { return field<int32_t>(0x1a34); }
    int32_t& furnish_walls() { return field<int32_t>(0x1a38); }

    // Beginning and end: restaurant_life.cpp
    void construct(int size, int company, int city);            // in uninitialized memory
    void construct(SaveStream&, Company& owner);
    void load(SaveStream&, Company& owner);
    void save(SaveStream&);
    void destroy();
    void* destroy_and_release(int release);                     // original code calls it through the vtable
    void choose_name();
    void move_into(Building*);
    void show_flooring(int kind, int pattern);
    void show_walls(int kind);
    void enlarge();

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
    int count_present(uint32_t job);
    bool is_open(int minutes_ahead);
    int shift_of(Employee*);                                    // id in staff(), or -1
    int hire(Shift*, uint32_t job, int slot);
    void dismiss(Shift*, int keep_view);
    void staff_changed();
    void check_staff();                                         // these four update the signs on the city map
    void check_stock();
    void check_menu();
    bool check_equipment();                                     // true: something is missing
    void check_all();
    void menu_changed();
    void set_own_pizza(Pizza*);
    void remove_own_pizza();
    double purchase_factor();
    int courtesy_bonus();
    double speed_factor();
    int pressure_effect();
    void add_pressure();                                        // every step
    void update_speeds();
    int motivation_loss(int kind);                              // of a cook, waiter or helper at the end of a shift
    int baking_time(Employee* cook, int pizzas);
    void send_staff(int hour);

    // Furniture of a room in use: restaurant_room.cpp
    List* furniture_of(uint32_t kind);                          // to be deleted by the caller
    bool owns(Furniture*);
    Furniture* furniture_on(int tile);
    Furniture* litter_on(int tile);
    bool stands_at_table(Furniture&);
    int count_usable_chairs();
    Furniture* find_free_chair(Person*, int reserve, int32_t* free);
    void add_furniture(Furniture*, int column, int row);
    void remove_furniture(Furniture*);
    double repair_price(Furniture&, float* value);
    bool repair_all(int really, int below, float* price);
    void repair_by_manager();
    bool repair(Furniture&);
    void sell(Furniture*);
    void sell_and_rejoin(Furniture*);
    void wear_out();
    void clear_room(int keep_money);
    void drop_litter();
    void remove_litter(Furniture*);
    void remove_all_litter();
    MapNode* nearest_litter(MapNode& from, int32_t* tile, uint32_t* direction);
    void start_furnishing(float money);
    void finish_furnishing();

    // Ingredients and orders: restaurant_stock.cpp
    void create_stocks();
    Stock* stock(int id);
    int choose_empty_stock();                                   // id, or -1
    int choose_full_stock();
    MapNode* beside_stock(Stock*);
    void deliver(int id);
    void clear_stock(Stock&);
    void stocks_changed();
    int remove_stock(int id);                                 // together with its box
    void remove_all_stocks();
    void throw_away(int id);
    void throw_away_stale(int freshness);
    int mean_freshness();
    double ingredient_factor();                                 // of the price
    int bake(Order*, int remember);                             // returns the pizzas
    void add_served(Order*);
    Order* order_of(int guest);
    void remove_served(Person&);

    // The passing of time: restaurant_day.cpp
    void pass_hour(int hour);
    void pass_slot(int hour);
    void pass_day(int with_warnings);
    void forget_reports();
    void copy_reports(SlotReport* to);
    void count_guest(int type, int woman);
    void guest_came(int type);
    bool update_stars();                                        // true: one more
    void add_victim();
    void close_books();
    int hygiene_problem();                                      // number of a text, or 0; so are the next two
    int staff_problem();
    int crime_problem();
    int count_litter();
    bool is_warm_enough(int type);

    // People inside: restaurant_people.cpp
    Person* person(int i);
    Person* cleaner();
    Person* nearest_eater(Person&);
    Person* nearest_vermin(Person&);
    void add_order(Person&);
    void add_meal(Person&);
    void add_replacement(Person&);
    int count_guards();
    int count_police();
    int count_harmless_gangsters();
    int count_gangsters();
    int count_enemies(int kind);                                // of a gangster or guard
    int count_vermin();
    int count_armed();
    bool is_seat_taken(Furniture&, Person* except);
    void expel(Person*);
    void expel_intruders();
    bool expel_killers();
    void breed_vermin();
    void switch_off(int yes);                                   // the light
    void switch_on(int yes);
    void frighten_guests(int bubble);
    void lose_chair(Furniture&);
    bool is_locked();
    void set_locked(int);
    bool request_change(int change);
    bool set_pending_change(int change);
    void furnish_as(int style, int floor, int walls, int money);
    int wait_for_empty_room();
    void do_pending_change();
    void finish_rebuilding();
    bool belongs_to_user();
    void update_company_sign();
    void rename(const char*);
    void forget_rivals();
    void pick_people(List* hits, int x, int y);                 // restaurant_pick.cpp
    void pick_furniture(List* hits, int x, int y);
    Hit* pick(int x, int y);
    int count_rivals();
};

// How the guests would like a single employee.
void rate_employee(Employee&, int32_t (&ratings)[kGuestTypes]);
// Sides and corners of a chair, given by its top left cell, that are open for two cells or belong to a table: 0..8.
int count_free_sides(int row, int column, const FloorPlan&);
// Points for long rows: chairs side by side, and large blocks of tables.
int count_crowding(const FloorPlan&);
// Empties the list and releases what it holds.
void release_all(List*);

// Functions of the original outside this part, until they are native.
class RestaurantPorts {
public:
    enum class Notice { Money, Menu, StaffHours, StaffLeft, Stock, Rebuilt };
    enum class Alarm { Victims = 3, Vermin = 4, NoGuard = 5, Fright = 7 };
    virtual Game& game() = 0;
    virtual void notify(Notice) = 0;                            // redraws a view that is open
    virtual void show_money(int64_t before, int64_t change) = 0;
    virtual void mission_income(int32_t amount) = 0;
    virtual void left_debt(Company&) = 0;
    virtual void raise(Alarm, Building&) = 0;                   // tells the user, unless that message is still open
    virtual void stars_changed(Restaurant&, bool more) = 0;
    virtual void change_reputation(int company, int amount) = 0;
    virtual void play_sound(Restaurant&, int sound) = 0;
    virtual void say(Restaurant&, int kind, int phrase, bool man) = 0;
    virtual void destroy(Object*) = 0;                          // through its virtual destructor

    // Pizzas, companies, cities
    virtual double accepted_price(City&, int type) = 0;
    virtual int count_pizzas(Company&) = 0;                     // on the menu of all its restaurants
    virtual Pizza* pizza(Company&, int) = 0;
    virtual double pizza_price(Pizza&, Restaurant&) = 0;
    virtual int pizza_rating(Pizza&, Restaurant&, int type, float price) = 0;
    virtual int32_t* pizza_amounts(Pizza&) = 0;                 // [kIngredients], grams
    virtual void remember_sale(Pizza&, Order&, Restaurant&) = 0;
    virtual void* campaign(Company&, int restaurant) = 0;       // nullptr when none is running
    virtual int campaign_rating(void* campaign, int company, int type) = 0;
    virtual void menus_changed(Company&) = 0;                   // of all its restaurants
    virtual double market_factor(Company&, City&, Restaurant&) = 0;
    virtual double empty_stock(Stock&, Company&) = 0;       // returns what the ingredients were worth
    virtual int guards_wanted(Company&) = 0;
    virtual int count_guards_of(Company&, Restaurant&) = 0;
    virtual Account* company_account(Company&, int day) = 0;
    virtual Account* create_account(int day, int year) = 0;
    virtual int count_people(Building&, int kind) = 0;
    virtual int outside_temperature(City&) = 0;
    virtual List* homes_near(City&, MapNode& node, int radius) = 0;     // to be deleted by the caller
    virtual List* find_rivals(City&, Building&) = 0;
    virtual void set_sign(City&, Building&, int sign, bool visible) = 0;
    virtual void show_company_sign(City&, Building&, Company&) = 0;
    virtual void name_changed(Building&) = 0;

    // Maps and furniture
    virtual void draw_floor_plan(Map&, FloorPlan&) = 0;         // the plan has to be empty
    virtual void plan_to_map(Map&, int column, int row, int& map_column, int& map_row) = 0;
    virtual int direction_of(Furniture&, int graphic) = 0;      // -1: this is not one of its pictures
    virtual void set_picture(Map&, Map::Tile&, int picture) = 0;
    virtual void clear_tile(Map&, Map::Tile&) = 0;
    virtual void redraw(Map&, Map::Tile&, int half_width, int half_height) = 0;
    virtual void redraw_table(Map&, Map::Tile&) = 0;
    virtual void end_rebuilding_view() = 0;
    virtual int find_store_tiles(Map&, int32_t (&columns_and_rows)[160]) = 0;
    virtual MapNode* random_node(Map&) = 0;
    virtual void tile_of(Map&, MapNode&, int& column, int& row) = 0;
    virtual int path_length(Map&, MapNode& from, MapNode& to) = 0;
    virtual List* tables_joined_to(Map&, Furniture&) = 0;       // to be destroyed by the caller
    virtual void split_tables(Map&, List*) = 0;
    virtual void join_tables(Map&, Restaurant&) = 0;
    virtual FurnitureType* furniture_type(FurnitureKind, int style, int grade, int32_t& number) = 0;
    virtual Furniture* construct_furniture(void* memory, int type, int variant) = 0;
    virtual double furniture_price(FurnitureType&, Player&) = 0;
    virtual int furniture_value(Furniture&, Player&) = 0;       // when it is sold
    virtual void set_condition(Furniture&, int) = 0;
    virtual void break_down(Furniture&, Restaurant&) = 0;
    virtual void replace_broken(Furniture&, Map&) = 0;
    virtual void unlink(Furniture&, Map&) = 0;

    virtual Map* load_map(void* memory, const char* file) = 0;
    virtual bool has_nodes(Map&) = 0;
    virtual void create_nodes(Map&, Restaurant&) = 0;
    virtual void load_floor(Map&, const char* file) = 0;
    virtual void set_walls(Map&, int size, int kind) = 0;
    virtual void add_map(Map*) = 0;                             // to the list of all maps
    virtual void remove_map(Map*) = 0;
    virtual int number_of_map(Map*) = 0;
    virtual Map* map_by_number(int) = 0;
    virtual void show_map(Map*) = 0;                            // nullptr: none
    virtual void show_background(const char* file) = 0;
    virtual void lock_views() = 0;
    virtual void unlock_views() = 0;

    // Beginning, end and saved games
    virtual const char* restaurant_name(int) = 0;               // 0..69
    virtual Building::RentedRoom* construct_room(void* memory, int size, int company) = 0;
    virtual void rent_room(Building::RentedRoom&, int size, int company) = 0;
    virtual void resize_room(Building::RentedRoom&, int size) = 0;
    virtual void building_is_free(Building&) = 0;
    virtual void start_building(City&, Building&, int company) = 0;
    virtual Account* load_account(void* memory, SaveStream&) = 0;
    virtual void save_account(Account&, SaveStream&) = 0;
    virtual Furniture* load_furniture(void* memory, SaveStream&) = 0;
    virtual void save_furniture(Furniture&, SaveStream&) = 0;

    // People
    virtual Box box_of(Person&, Map&) = 0;
    virtual void box_of(Furniture&, Map&, Box&) = 0;            // leaves the box alone when there is no picture
    virtual int tile_under(Person&, Map&) = 0;
    virtual bool is_on_picture(Furniture&, Map&, int x, int y) = 0;
    virtual Hit& picked() = 0;
    virtual int skill(Employee&) = 0;                           // with age and other influences
    virtual int speed(Employee&) = 0;
    virtual int health(Employee&) = 0;
    virtual int ability(Employee&) = 0;                         // all of them
    virtual int expected_wage(Employee&, Player&) = 0;
    virtual void set_wage(Employee&, int) = 0;
    virtual void pay_wage(Employee&) = 0;
    virtual void set_off_duty(Person&, Restaurant*, bool) = 0;
    virtual void send_to(Person&, int gait, Building&) = 0;
    virtual void set_errand(Person&, int) = 0;
    virtual void set_activity(Person&, int) = 0;
    virtual void set_walking_speed(Person&, double) = 0;
    virtual void set_carrying(Person&, bool) = 0;
    virtual void stop_restocking(Person&, Restaurant&) = 0;
    virtual void stop_animation(Person&) = 0;
    virtual void stop_walking(Person&) = 0;
    virtual bool is_walking(Person&) = 0;
    virtual void live_in(Person&, Building*) = 0;
    virtual void show_bubble(Person&, int) = 0;
    virtual void set_patience(Person&, int) = 0;
    virtual void remember_visit(Person&, Restaurant&, int rating) = 0;
    virtual Map::Tile* leave_seat(Person&) = 0;                 // frees the place at the table
    virtual void set_dark(Person&, bool) = 0;
    virtual void place(Person&, MapNode*) = 0;
    virtual void position(Person&, int& x, int& y) = 0;
    virtual void remove_person(Building&, Person&) = 0;         // it stays alive
    virtual void expel_person(Building&, Person&) = 0;
    virtual void delete_person(Person&) = 0;
    virtual void call_cleaner(City&, Restaurant&) = 0;
    virtual Person* create_person(City&, int kind, Restaurant&) = 0;
    virtual void blow_up(City&, Building&) = 0;

    // Computer players, who also furnish for the user
    virtual void plan_while_closed(Restaurant&) = 0;
    virtual void stop_planning() = 0;                           // waits for the thread of the computer players
    virtual void go_on_planning() = 0;
    virtual void furnish_by_size(Restaurant&) = 0;
    virtual void furnish(Restaurant&, int player, int style, int floor, int walls, int money) = 0;
protected:
    ~RestaurantPorts() = default;
};
void set_restaurant_ports(RestaurantPorts&);
RestaurantPorts& restaurant_ports();
} // namespace pc2::sim
