#pragma once
// A company: restaurants, warehouses, recipes, staff, criminals and money.
#include "sim/building.h"
#include "sim/list.h"
#include "sim/person.h"
#include "sim/account.h"

namespace pc2::sim {
struct AdCampaign;
struct Building;
struct City;
struct Player;
struct Recipe;
struct Restaurant;
struct Score;
struct Supplier;
struct Warehouse;

// A guard, thug, gangster or courier, in Company::staff.
struct Henchman {
    int32_t person;                                                     // id in Game::people
    Role role;
};
enum class Trait : int32_t { Success, Strength, Health };               // what training improves, percent
// Of a guard for a day. The talent of his boss makes guards and their training cheaper.
constexpr int32_t guard_percent(int32_t talent) { return 100 - 30 * talent; }
constexpr int32_t guard_wage(int32_t talent) { return guard_percent(talent) * 500 / 100; }

// Of the companies in a game, as the player chooses them; red, green, blue from the lowest byte.
inline constexpr uint32_t kCompanyColours[] = {0xc8, 0xedff, 0xff0000, 0xa600, 0xcd00cd, 0xe7e700, 0x65ff, 0x7da300};
struct Company : Object {
    static constexpr uint32_t kBytes = 0x1f0;
    static constexpr double kMostMoney = 999'999'999.0;
    static constexpr int kMostHeadquartersLevel = 3;
    static constexpr int kMostLevel = 3;                                // of guards, thugs and gangsters

    static constexpr uint32_t kNameBytes = 64;
    static constexpr int kCrimeCounters = 9;                            // from annoyances() to bombs_foiled()

    char* name() { return &field<char>(0x08); }
    int32_t& number() { return field<int32_t>(0x48); }
    int32_t& player() { return field<int32_t>(0x4c); }
    int32_t& contest_entry() { return field<int32_t>(0x50); }           // -1: takes no part
    int32_t& contests_won() { return field<int32_t>(0x54); }
    int32_t& contests_started() { return field<int32_t>(0x58); }
    uint16_t& automatic() { return field<uint16_t>(0x5c); }             // tasks the computer does for the player: kInventsRecipes, ...
    int32_t& headquarters_level_since() { return field<int32_t>(0x60); }
    int32_t& guard_level() { return field<int32_t>(0x64); }
    int32_t& thug_level() { return field<int32_t>(0x68); }
    int32_t& gangster_level() { return field<int32_t>(0x6c); }
    int32_t& annoyances() { return field<int32_t>(0x70); }              // crimes; own ones unless it says otherwise
    int32_t& attacks() { return field<int32_t>(0x74); }
    int32_t& fights() { return field<int32_t>(0x78); }                  // this and the next ones count since the start of the game
    int32_t& police_calls() { return field<int32_t>(0x7c); }            // against criminals
    int32_t& gangsters_lost() { return field<int32_t>(0x80); }
    int32_t& gangsters_arrested() { return field<int32_t>(0x84); }
    int32_t& bombs_set() { return field<int32_t>(0x88); }
    int32_t& kills() { return field<int32_t>(0x8c); }
    int32_t& bombs_foiled() { return field<int32_t>(0x90); }
    int32_t* protection_price() { return &field<int32_t>(0x94); }       // these four by number of the company that pays us
    uint8_t* protects() { return &field<uint8_t>(0xac); }
    int32_t* protection_income() { return &field<int32_t>(0xb4); }
    int32_t* protection_hours() { return &field<int32_t>(0xcc); }
    uint8_t (&medal_counts())[10] { return field<uint8_t[10]>(0xe4); } // the program never fills these
    int32_t& reputation() { return field<int32_t>(0xf0); }              // percent
    int32_t (&reputations())[3] { return field<int32_t[3]>(0xf0); }     // the one before is the first of these; their average counts for a mission
    int32_t& missions_achieved() { return field<int32_t>(0xfc); }
    int32_t& missions_failed() { return field<int32_t>(0x100); }
    double& money() { return field<double>(0x108); }
    List& recipes() { return field<List>(0x110); }
    List& campaigns() { return field<List>(0x12c); }
    List& restaurants() { return field<List>(0x148); }
    List& accounts() { return field<List>(0x164); }
    List& warehouses() { return field<List>(0x180); }
    List& scores() { return field<List>(0x19c); }
    List& staff() { return field<List>(0x1b8); }                        // of Henchman
    Ptr<Recipe>& contest_recipe() { return field<Ptr<Recipe>>(0x1d4); }
    Ptr<Building>& headquarters() { return field<Ptr<Building>>(0x1d8); }
    uint32_t& colour() { return field<uint32_t>(0x1dc); }
    int32_t& logo() { return field<int32_t>(0x1e0); }
    int32_t& shows_ranges() { return field<int32_t>(0x1e4); }           // how far the advertising of the branches reaches, on the map
    int32_t& hours_in_debt() { return field<int32_t>(0x1e8); }

    static constexpr uint16_t kInventsRecipes = 0x10, kChoosesMenu = 0x20;

    // --- Life of the object: company.cpp and company_save.cpp
    Company* create(int32_t player_number);
    Company* load(Reader&);                                             // creates it from a saved game
    void read(Reader&);
    void save(Writer&);
    void destroy();
    Company* destroy_and_free(bool free);                               // for virtual calls
    void start_campaign();                                              // first recipes, of a computer player also restaurants
    void go_bankrupt(bool for_good);
    Player* leader();
    int32_t colour_index();                                             // 7: none of the usual ones
    int32_t level();                                                    // of the headquarters, 0: none
    void lose_official_favour();                                             // a fifth of it

    // --- Money: company_money.cpp
    // The account of a quarter, or nullptr.
    Account* account(int32_t quarter);
    void open_account();
    // False, and nothing is paid, when only_with_cover is set and the money is not there. Otherwise cash may become negative.
    bool pay(Expense, float amount, bool only_with_cover, int32_t quarter);
    void earn(Income, float amount, int32_t quarter, bool silent);      // silent: does not count for missions
    void forget_overdraft();                                            // when there is money again
    double income(int32_t category, int32_t year, int32_t quarter);
    double expenses(int32_t category, int32_t year, int32_t quarter);
    double profit(int32_t year, int32_t quarter);                       // of the accounts
    double profit_of_last_year();                                       // of the restaurants, over four quarters
    double income_with_restaurants(int32_t category, int32_t quarter);
    char* account_name(int32_t category, int32_t year, int32_t quarter);  // a restaurant's name at that time
    void close_quarter(bool year_ends);
    void close_year(int32_t year);
    void add_score();
    void work_hour(int32_t hour, int32_t quarter, int32_t year);
    void advertise(int32_t hour);

    // --- Restaurants, warehouses and advertising: company_places.cpp
    int32_t add_restaurant(Restaurant*);                                // returns its id
    void remove_restaurant(Restaurant*);
    void remove_warehouse(Warehouse*);
    int32_t restaurants_in(int32_t city);
    int32_t built_restaurants();
    Restaurant* restaurant_nearest_to(Building*);
    void menu_changed();
    Warehouse* warehouse_in(Building*);
    int32_t position_of_warehouse(Warehouse*);                          // -1: not ours
    Warehouse* warehouse_for(Restaurant*);
    void supply_from(Restaurant*, Warehouse*);                          // instead of any other warehouse
    void collect_warehouses(List& to, int32_t supplier);
    int32_t usual_supplier();                                           // of most warehouses, -1: none
    double ingredient_price(City&, Supplier*);                          // factor
    AdCampaign* advertising_of(int32_t restaurant);
    AdCampaign* company_advertising();
    AdCampaign* poster_on(Building*);
    void stop_advertising(AdCampaign*, bool remove);
    void show_posters();

    // --- Recipes: company_recipes.cpp
    int32_t recipes_on_menu();
    Recipe* recipe_on_menu(int32_t position);
    int32_t position_of_recipe(Recipe*);                                // -1: not ours
    int32_t menu_position_of(Recipe*);                                  // where it is or would be on the menu
    void remove_recipe(Recipe*);
    void put_on_menu(Recipe*, bool on);
    bool uses(Recipe*);                                                 // on the menu, or special in a restaurant
    bool is_special(Recipe*);
    double sales_share(Recipe*, int32_t restaurant);                    // percent of what the menu earned this quarter
    Recipe* most_sold_to(const uint8_t* groups, Restaurant* with_special);
    Recipe* best_earner_with(const uint8_t* groups, Restaurant* with_special);
    int32_t rarest_group(int32_t limit);                                // the group with the fewest recipes, if fewer than limit
    Recipe* best_unused_for(int32_t group);
    int32_t average_rating(int32_t group);
    void forget_sales();
    List* slow_sellers();                                               // the caller deletes the list
    void favourite_ingredients(int32_t& first, int32_t& second);
    int32_t favourite_kind();                                           // of ingredients, 1..6, or 0
    int32_t most_sold(int32_t quarter);                                 // of one recipe
    int32_t all_sold(int32_t quarter);
    void prepare_contest_recipe();

    // --- Statistics over all restaurants, or one: company_statistics.cpp
    int32_t most_guests(Restaurant*);
    int32_t most_guests_in_a_quarter(Restaurant*);
    int32_t guests(int32_t group, int32_t time, Restaurant*);
    int32_t guests_in_quarter(int32_t group, int32_t quarter, Restaurant*);
    double sales(int32_t group, int32_t time, Restaurant*);
    double most_sales(Restaurant*);
    double most_sales_in_a_quarter(Restaurant*);
    double sales_in_quarter(int32_t group, int32_t quarter, Restaurant*);
    double fixed_costs(int32_t kind, int32_t quarter, Restaurant*);
    double most_fixed_costs(Restaurant*);
    int32_t use_of_capacity(int32_t kind, int32_t time, Restaurant*);
    int32_t most_use_of_capacity(Restaurant*);

    // --- Staff and crime: company_staff.cpp
    int32_t workers(uint32_t profession);                               // cooks and so on in all restaurants
    int32_t average_worker();                                           // skill plus speed
    void hire(int32_t person, Role);
    void dismiss(int32_t person);
    void dismiss_person(Person*);
    void lose(int32_t person);                                          // somebody who is gone, without sending him home
    void forget_employee(int32_t person);
    Henchman* henchman(Person*);
    int32_t available(int32_t kind);                                    // not in prison or hospital; kAll
    int32_t available_away(int32_t kind);                               // and standing somewhere else than at the headquarters
    int32_t idle(Role);                                           // waiting in the street
    Henchman* find_idle(Role);
    Henchman* weakest_idle(Role);
    int32_t guards_of(Restaurant*, Role);
    int32_t staff_inside(Restaurant*, Role, Job);
    Henchman* guard_of(Restaurant*, int32_t inside);
    void train_guards();
    void train_thugs();
    void train_gangsters();
    void refresh_staff(Role);
    int32_t guard_training_price();                                     // 0: no further training
    int32_t thug_training_price();                                      // -1: not possible now
    int32_t gangster_training_price();
    int32_t crime_training_price(int32_t level_now, int32_t first, int32_t second);
    bool buy_guard_training();
    int32_t trait(Role, Trait);
    int32_t most_staff(Role);                                     // what the headquarters allow
    bool has_staff_at(Building*);
    void staff_report(Building*, int32_t counts[8], char* tasks);
    bool staff_report_for(Company& where, int32_t place, int32_t counts[8], char* tasks);
    void demand_protection(Restaurant*, int32_t price, Henchman*);
    void start_protection(int32_t payer);
    void end_protection(int32_t payer, int32_t ended_by, bool staff_too);
};
// People who demand or collect protection money from a company go home, or go on collecting.
void recall_collectors(int32_t payer, bool home);
} // namespace pc2::sim
