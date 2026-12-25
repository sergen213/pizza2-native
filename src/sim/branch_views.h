#pragma once
// The pages of the user's restaurants and of his recipes: what they remember, and what they need from the rest of the game.
#include <functional>
#include <span>
#include <string>
#include <vector>
#include "sim/account.h"
#include "sim/ad_campaign.h"
#include "sim/employee.h"
#include "sim/gui_window.h"
#include "sim/recipe.h"
#include "sim/stream.h"

namespace pc2::sim {
struct Applicant;
struct City;
struct Company;
struct Missions;
struct Person;
struct Restaurant;

// The ingredients on the left of a pizza that is being made, twelve at a time, and the one that hangs on the mouse.
struct IngredientShelf {
    int32_t& kind;                                          // kind::Vegetable...
    int32_t& held;                                          // position in the list; -1: none
    int32_t& cut;
    int32_t& dx;                                            // from the mouse to the corner of the picture
    int32_t& dy;
    Ptr<List>& ingredients;                                 // of Ingredient
    int32_t& first_row;
    int32_t& placed;                                        // toppings that are seen: those after it were taken back
    Ptr<Recipe>& recipe;
};
// A table of the ingredients that a recipe has.
struct IngredientTable {
    Ptr<Recipe>& recipe;
    int32_t& first;                                         // line
    int32_t& by_weight;                                     // otherwise by cost
    int32_t* order;                                         // [kIngredients]
};
// A list of eight or six recipes with a scroll bar.
struct RecipeOrder {
    Ptr<int32_t>& positions;                                // sorted
    int32_t& first;                                         // line
    int32_t& marked;
};
enum class Deletion : int32_t { Asked, Yes, No };           // of a recipe that is in use

// The pages keep this while they are closed, some of it even in saved games.
struct BranchViews {
    Ptr<Restaurant>& balance_of;
    struct {
        Ptr<Restaurant>& restaurant;
        int32_t& music;
        int32_t& shelf;                                     // number of the kind of furniture that is shown
        int32_t& colour;
        int32_t& button;                                    // that is pressed, -1: none
    } furnishing;
    struct {
        Ptr<gui::Font>& font;
        int32_t* shows;                                     // [4], curves of the chart
    } information;
    struct {
        Ptr<Restaurant>& restaurant;
        int32_t& architect;                                 // 0..2, the best one
        int32_t& colour;                                    // of the floor
        int32_t& style;
        int32_t& ovens;                                     // 0..2, the largest ones
        int32_t& price;
    } decorator;
    Ptr<Restaurant>& managed;
    struct {
        Ptr<Company>& company;
        int32_t& restaurant;                                // id
        int32_t& first;                                     // line of the plan
        int32_t& marked;                                    // position in the plan, -1: nobody
    } staff;
    struct {
        int32_t& profession;                                // kGuards or a Profession
        int32_t& position;
        Ptr<List>* applicants;                              // [4], by the order of the buttons
        Ptr<Applicant>& applicant;
        Ptr<Person>& guard;
        int32_t& slot;                                      // when the shift begins, one further than Shift::slot
    } hiring;
    struct {
        RecipeOrder order;
        Ptr<Company>& company;
        int32_t& count;                                     // of recipes on the menu
        int32_t& sorted_by;
        Ptr<List>& choices;
    } menu;
    struct {
        uint8_t& is_off;
        int32_t* ingredients;                               // sorted by name
        int32_t* slogans;
        Ptr<AdCampaign>& campaign;
        int32_t& ingredient;                                // position in the sorted list, from 1; 0: none
    } advertising;
    struct {
        Deletion& answer;
        int32_t& clicked;                                   // button
        RecipeOrder order;
        Ptr<List>& files;
    } book;
    IngredientShelf editor, contest_editor;
    uint8_t& holds_ingredient;                              // in one of the two
    uint8_t& new_recipe_is_empty;                           // no use in making another one
    struct {
        int32_t& precision;                                 // 0..2, as for Recipe::invent()
        int32_t& city;
        float& price;
        int32_t& group;
    } inventor;
    struct {
        RecipeOrder order;
        int32_t& file;
        int32_t& removed;                                   // position on the menu
        char* name;                                         // of the file
        Ptr<List>& choices;
        uint8_t& by_cost;                                   // otherwise by their share of the sales
    } card;
    struct {
        Ptr<Recipe>& recipe;
        Ptr<Company>* entrants;                             // [kCompanies]
        int32_t& company;                                   // whose recipe is shown
    } contest;
    IngredientTable contest_table, table;
    Deletion& table_answer;
    struct {
        Ptr<Company>& company;
        int32_t& position;                                  // of the recipe
        uint8_t& right_click_is_free;                       // the next one drops the ingredient; 0: the chopper took it
    } pizza;
};

enum class PageEnd { Furnishing, Information, HireStaff, BranchMenu, RecipeBook, CreateRecipe, MenuCard, CreateContestRecipe, PizzaEditor };
enum class SavedKind { Recipe, Menu };                      // files of the user

class BranchPorts {
public:
    virtual BranchViews& views() = 0;
    virtual void at_end(gui::Window&, PageEnd) = 0;         // which function is called when the window ends

    // Other pages
    virtual void show_extension_price(gui::Window&) = 0;
    virtual void show_employee(gui::Window&, Company&, int32_t restaurant, int32_t position) = 0;       // in the plan
    virtual void show_plan(gui::Window&, int32_t first, Company&, int32_t restaurant, int32_t marked) = 0;
    virtual void show_guests(gui::Window&, int32_t id, int32_t company, const int32_t (&guests)[8][8]) = 0; // [group][company]
    virtual void show_face(gui::Window&, int32_t id, Employee&) = 0;
    virtual uint32_t open_recipe_page() = 0;                // returns the number of the window
    virtual void mark_recipe_tab(gui::Window& tabs) = 0;
    virtual void drop_ingredient(bool in_contest, const Point& mouse) = 0;     // drop_ingredient_in_...(), by address: the wide screen moves the place
    virtual void show_time(gui::Window&) = 0;
    virtual void open_money(gui::Window&, int32_t id, double amount) = 0;
    virtual void close_money() = 0;
    virtual void process_messages() = 0;                    // of the window system, once; then waits for the next input
    virtual bool program_ends() = 0;

    // The game
    virtual double flooring_price(int32_t style) = 0;
    virtual double wall_price(int32_t style) = 0;
    virtual Person* next_unemployed(Person&) = 0;           // with the same trade; after the last one the first
    virtual int32_t staff_problem(Person&) = 0;             // number of a sentence that he says
    virtual void sort_ingredients(int32_t* by_name, int32_t* unsorted) = 0;
    virtual int32_t next_company(int32_t after) = 0;        // of a rival, -1: none; so is the next one
    virtual int32_t previous_company(int32_t before) = 0;
    virtual bool contest_is_open() = 0;                     // some rival still takes part

    // Companies
    virtual int32_t recipes_on_menu(Company&) = 0;
    virtual Recipe* recipe_on_menu(Company&, int32_t position) = 0;
    virtual int32_t position_of_recipe(Company&, Recipe*) = 0;      // -1: not ours
    virtual int32_t menu_position_of(Company&, Recipe*) = 0;
    virtual double sales_share(Company&, Recipe&, int32_t restaurant) = 0;
    virtual void put_on_menu(Company&, Recipe*, bool on) = 0;
    virtual void menu_changed(Company&) = 0;
    virtual void remove_recipe(Company&, Recipe*) = 0;
    virtual bool is_special(Company&, Recipe&) = 0;                 // of one of the restaurants
    virtual int32_t average_rating(Company&, int32_t group) = 0;
    virtual int32_t use_of_capacity(Company&, int32_t kind, int32_t slot, Restaurant*) = 0;
    virtual int32_t most_use_of_capacity(Company&, Restaurant*) = 0;
    virtual int32_t restaurants_in(Company&, int32_t city) = 0;
    virtual bool pay(Company&, Expense, float amount, bool only_with_cover) = 0;
    virtual void earn(Company&, int32_t kind, float amount) = 0;
    virtual void hire(Company&, int32_t person, Role) = 0;
    virtual int32_t guard_trait(Company&, int32_t trait) = 0;
    virtual AdCampaign* advertising_of(Company&, int32_t restaurant) = 0;
    virtual void stop_advertising(Company&, AdCampaign&) = 0;
    virtual void start(AdCampaign&, int32_t company) = 0;
    virtual int32_t strength(AdCampaign&) = 0;
    virtual int32_t rating(AdCampaign&, int32_t company, int32_t group) = 0;
    virtual int32_t expected_effect(AdCampaign&, int32_t company) = 0;
    virtual int32_t bar_length(int32_t rating) = 0;
    // Missions. What a mission asks for, by number in the order of the original
    enum class Task : int32_t { ExtendRestaurant = 12, Advertise = 15, LargestRestaurant = 16, GoodAdvertising = 26 };
    virtual void note(Missions&, Task) = 0;
    virtual void check(Missions&, Task) = 0;

    // Files of the user, below the directory of saved games
    virtual std::vector<std::string> files(SavedKind) = 0;          // with extension, in the order of the system
    virtual bool exists(SavedKind, const char* name) = 0;           // name without extension
    virtual bool write(SavedKind, const char* name, const std::function<void(Writer&)>&) = 0;          // false: it could not be written
    // read() returns false when it does not want the file. The result is false then, too, and when the file could not be read.
    virtual bool read(SavedKind, const char* file, const std::function<bool(Reader&)>& read) = 0;
    virtual int32_t& file_version() = 0;                            // of the file that is read
protected:
    ~BranchPorts() = default;
};
void set_branch_ports(BranchPorts&);
BranchPorts& branch_ports();
inline BranchViews& branch_views() { return branch_ports().views(); }

// ---- the pages of a restaurant: they fill the window that was just opened, or fill it again
void fill_branch_expansion(gui::Window&);
void fill_branch_balance(gui::Window&);
void fill_branch_furnishing(gui::Window&);
void fill_branch_information(gui::Window&);
void fill_branch_decorator(gui::Window&);
void fill_branch_manager(gui::Window&);
void fill_branch_staff(gui::Window&, bool of_chosen_person, bool speaks);
void fill_hire_staff(gui::Window&, bool speaks);
void fill_branch_menu(gui::Window&, bool is_new);
void fill_branch_advertising(gui::Window&);
// Their parts that other pages show too
void draw_capacity(gui::Window&, int32_t id, gui::Font&, Restaurant*, const int32_t* shows); // null: all restaurants
void show_guests(gui::Window&, int32_t id, int32_t company, Restaurant*);

// ---- the pages of the recipes
void fill_recipe_book(gui::Window&);
void fill_create_recipe(gui::Window&, bool is_new);
void fill_automatic_recipes(gui::Window&);
void fill_menu_card(gui::Window&, bool is_new);
void fill_contest_task(gui::Window&);
void fill_create_contest_recipe(gui::Window&);
void fill_recipe_ingredients(gui::Window&);                 // of the contest
void fill_contest_ingredients(gui::Window&);                // of the shown recipe
void fill_pizza_editor(gui::Window&);

void drop_ingredient_in_editor(int32_t x, int32_t y);       // where the mouse is; these two make the held ingredient a topping
void drop_ingredient_in_contest(int32_t x, int32_t y);
void remove_toppings(gui::Window&);                         // the pictures
void forget_recipe(Recipe*);                                // it is going to be deleted
void make_name_unique(int32_t company, char* name, const char* wish);   // among the recipes of the company

// ---- the ends of the pages
void end_branch_furnishing();
void end_branch_information();
void end_hire_staff();
void end_branch_menu();
void end_recipe_book();
void end_create_recipe();
void end_menu_card();
void end_create_contest_recipe();
void end_pizza_editor();

// ---- saved games keep what some pages showed last
void save_furnishing_view(Writer&);
void load_furnishing_view(Reader&);
void save_information_view(Writer&);
void load_information_view(Reader&);
void save_decorator_view(Writer&);
void load_decorator_view(Reader&);
void save_recipe_book_view(Writer&);
void load_recipe_book_view(Reader&);
void save_create_recipe_view(Writer&);
void load_create_recipe_view(Reader&);
void save_automatic_recipes_view(Writer&);
void load_automatic_recipes_view(Reader&);
void save_menu_card_view(Writer&);
void load_menu_card_view(Reader&);
} // namespace pc2::sim
