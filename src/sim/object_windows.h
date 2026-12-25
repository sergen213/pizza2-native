#pragma once
// Pages about other companies, and about what the user clicks: people, buildings, furniture. Several files share what is here.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include "sim/game_windows.h"
#include "sim/gui_ports.h"
#include "sim/gui_window.h"
#include "sim/missions.h"
#include "sim/person.h"
#include "sim/window.h"
#include "sim/window_events.h"

namespace pc2::sim {
struct Building;
struct AdCampaign;
struct City;
struct Company;
struct Employee;
struct Furniture;
struct Game;
struct List;
struct Portraits;
struct Restaurant;
struct SpriteLibrary;
struct Warehouse;
namespace gui { struct Font; }

// What windows tell these pages, or these pages the screen: ids of Note::Answer.
enum ObjectAnswer : int32_t {
    // to the screen that shows the page
    kRestaurantWasChanged = answer(2),          // the shown one, by somebody else
    kSubjectIsGone = answer(9),                 // in a restaurant: back to the first page
    kPosterWasPut = answer(18), kPosterWasRemoved = answer(19),
    kVisitRival = answer(86),                   // value: Restaurant*
    kVisitWarehouse = answer(87),               // value: Building*; so are the next ones without a remark
    kContestBegins = answer(91),
    kShowRivalRecipe = answer(92),             // value: Recipe*
    kVisitSupplier = answer(106),
    kBuildHere = answer(118),
    kObjectIsGone = answer(119),                // back to the first page
    kShowWarehouse = answer(120), kShowSupplier = answer(121),
    kRivalIsGone = answer(124),
    kExpansionBegins = answer(128),
    kVisitHeadquarters = answer(130),
    kRivalTabsHaveChanged = answer(137),
    kStarsHaveChanged = answer(140),
    // to a page: something may look different now
    kStaffHasChanged = answer(13), kStockHasChanged = answer(82),
    kOtherRestaurant = answer(94),              // chosen in the list, or with the arrows
    kDayHasPassed = answer(100), kHourHasPassed = answer(101), kPeopleHaveMoved = answer(103),
    kCustomersHaveChanged = answer(132), kConditionHasChanged = answer(133), kCriminalsHaveChanged = answer(138), kJailHasChanged = answer(139),
    kWarehouseIsGone = answer(141), kMayorHasChanged = answer(142), kStockWasDelivered = answer(148),
    // answers to questions and lists of the pages
    kSellEverything = answer(14), kChoosePosterStyle = answer(15), kChoosePosterIngredient = answer(16), kChooseCompetitor = answer(17), kChooseAdvertised = answer(20),
    kChooseBranch = answer(81), kEntice = answer(93), kBribeSkill = answer(95), kBribeSpeed = answer(96), kBribeMotivation = answer(97), kBeatUp = answer(98),
    kStartContest = answer(99), kChooseWarehouseSupplier = answer(104), kChooseWarehouse = answer(105), kGiveUpWarehouse = answer(107), kChooseDeliveries = answer(108),
    kGuardWasHired = answer(109), kChooseSupplier = answer(110),
};

// What these pages remember. They share one place in memory, so the original's layout is kept.
struct ObjectWindows {
    static constexpr int kCompanies = 6, kNames = 90;
    int32_t demanded;                                       // money for protection, on its slider
    uint8_t can_demand, unused_04[3];
    Ptr<Company> rival;                                     // of the page of information
    int32_t staff_position;                                 // in the list of a competitor's staff, -1: nobody works there
    Ptr<Company> staff_company;
    Ptr<Restaurant> staff_restaurant;
    int32_t first_recipe;                                   // of the menu, on its scroll bar
    Ptr<Company> menu_company;
    int32_t in_contest[kCompanies];                         // by number of the company
    Ptr<Restaurant> rival_restaurant;                       // that the screen of competitors shows
    Ptr<Object> rival_room;                                 // is only deleted
    Ptr<Restaurant> branch;
    int32_t branch_id;
    Ptr<gui::Font> branch_font;
    Ptr<Person> guard;                                      // who looks for work
    Ptr<Warehouse> rival_warehouse;
    Ptr<Company> hiring_company;
    Ptr<Building> site;
    int32_t least_freshness;                                // stock below it is thrown away
    int32_t warehouse_position;                             // in the company's list
    int32_t chosen_supplier;                                // is in the saved game
    Ptr<Warehouse> warehouse;
    int32_t deliveries_position;                            // the same for the page of deliveries
    int32_t first_customer;
    Ptr<Warehouse> deliveries;
    int32_t customer_order;                                 // 0: by name, 1: by share
    Ptr<int32_t> customers;                                 // positions of the restaurants in this order
    int32_t supplier;
    Ptr<Furniture> oven;
    int32_t oven_position;
    Ptr<List> ovens;
    int32_t poster_ingredients[kNames], poster_styles[kNames];  // in the order of their lists
    Ptr<Restaurant> poster_restaurant;                      // the nearest one
    Ptr<AdCampaign> poster;
    int32_t advertised;                                     // id of the restaurant
    int32_t poster_ingredient;                              // position in the list
    int32_t rival_poster_ingredients[kNames], rival_poster_styles[kNames];
    Ptr<AdCampaign> rival_poster;
    Ptr<City> police_city;
    Ptr<Company> police_company;
    Ptr<Person> guest;
};
static_assert(offsetof(ObjectWindows, rival_restaurant) == 0x38 && offsetof(ObjectWindows, ovens) == 0x8c && offsetof(ObjectWindows, rival_poster) == 0x640);
static_assert(sizeof(ObjectWindows) == 0x650);

// Functions of other windows that are not native yet, and the addresses that windows call when they end.
class ObjectWindowPorts {
public:
    enum class End { RivalScreen, Branch, Deliveries, Furniture, Oven, Guest };
    virtual uint32_t function(End) = 0;
    virtual ObjectWindows& state() = 0;
    virtual int32_t* branch_lines() = 0;                    // [4]: which curves of the use of capacity are shown
    virtual int32_t& furniture_range() = 0;                 // which button of the page of furniture is down, 0 to 2

    virtual Portraits& portraits() = 0;
    virtual SpriteLibrary& pictures() = 0;                  // of the maps
    virtual void show_annoyances(gui::Window&) = 0;
    virtual void on_right_click(gui::Window&, int32_t id, gui::Note, uint32_t value) = 0;
    virtual void on_employee_event(gui::Window&, int32_t id, gui::Note, uint32_t value) = 0;
    virtual void mark_rival_tab(gui::Window* tabs) = 0;
    virtual void show_clock(gui::Window&) = 0;
    virtual void show_room(Restaurant&) = 0;
    virtual List* rival_restaurants() = 0;                  // the caller deletes it
    virtual bool contest_runs() = 0;
    virtual void show_use_of_capacity(gui::Window&, int32_t canvas, gui::Font&, Restaurant&, const int32_t* lines) = 0;
    virtual void show_lost_guests(gui::Window&, int32_t canvas, int32_t company, Restaurant*) = 0;
    virtual void show_place(gui::Window&, int32_t canvas) = 0; // of the shown building
    virtual void show_talent(gui::Window&, int32_t id, int32_t value) = 0;
    virtual void sort_names(int32_t* ingredients, int32_t* styles) = 0;
    virtual bool is_in_use(Restaurant&, Furniture&) = 0;
    virtual Person* unemployed_before(Person&) = 0;         // of the same role; nullptr: none
    virtual Person* unemployed_after(Person&) = 0;
    virtual void show_people(gui::Window&, int32_t place, const int32_t (&counts)[36]) = 0; // by role
    virtual void show_plans(gui::Window&, int32_t place, const int32_t (&counts)[8][8]) = 0; // of guests, by part of the day and group
    virtual void show_guests(gui::Window&, int32_t place, const int32_t (&counts)[8]) = 0;
    virtual void count_plans(Building&, int32_t (&counts)[8][8]) = 0;
    virtual Person* free_official(int32_t office) = 0;
    virtual void call_back(Building* from, Person* except) = 0; // the user's criminals
protected:
    ~ObjectWindowPorts() = default;
};
void set_object_window_ports(ObjectWindowPorts&);
ObjectWindowPorts& object_window_ports();
inline ObjectWindows& object_windows() { return object_window_ports().state(); }

// ---- What fills the pages. speaks: the person greets the user, as he does when the page opens
void show_rival_attacks(gui::Window&);
void show_rival_furnishing(gui::Window&);
void show_rival_information(gui::Window&, bool of_building);    // of the shown building, or else of the shown restaurant
void show_rival_manager(gui::Window&);
void show_rival_staff(gui::Window&);
void show_rival_menu(gui::Window&);
void show_rival_contest(gui::Window&);
void open_rival_screen(gui::Window&);
void show_official(gui::Window&, bool speaks);
void show_mayor(gui::Window&, bool speaks);
void show_rival_branch(gui::Window&);
void show_criminal(gui::Window&);
void show_branch(gui::Window&);
void show_rival_employee(gui::Window&, bool speaks);
void show_unemployed_guard(gui::Window&);
void show_rival_headquarters(gui::Window&);
void show_rival_warehouse(gui::Window&);
void show_rival_guard(gui::Window&, bool speaks);
void show_own_criminal(gui::Window&);
void show_public_building(gui::Window&);
void show_hiring(gui::Window&);
void show_hired_criminals(gui::Window&);
void show_building_site(gui::Window&);
void show_stock(gui::Window&);
void show_warehouse(gui::Window&);
void show_warehouse_expansion(gui::Window&);
void show_deliveries(gui::Window&);
void show_supplier(gui::Window&);
void load_chosen_supplier(Reader&);                            // of the page about a supplier
void save_chosen_supplier(Writer&);
void show_furniture(gui::Window&);
void show_oven(gui::Window&);
void show_poster_advertising(gui::Window&);
void show_rival_poster(gui::Window&);
void show_police_station(gui::Window&);
void show_stadium(gui::Window&);
void show_pests(gui::Window&);
void show_own_guard(gui::Window&);
void show_guest(gui::Window&);
// When a page ends
void end_rival_screen();
void end_branch();
void end_deliveries();
void end_furniture();
void end_oven();
void end_guest();

// ---- Shared by these pages: view_objects.cpp
// The picture of a building, as small or in the size of a button. company: number of its colour, or -1
enum class BuildingPicture : int32_t { Large = 1, Small = 2 };
void show_building_picture(gui::Window&, int32_t sprite, BuildingPicture, int32_t id, int32_t colour, Building&);
void take_up_furniture(Furniture&);                         // the user moves it
void sell_shown_furniture(Furniture&);

// Of a text or of a button with a text.
template <class... A> void print(gui::Window& w, int32_t id, const char* format, A... a) {
    char text[0x400];
    std::snprintf(text, sizeof text, format, a...);
    w.tell(id, gui::Kind{}, gui::Message::SetText, 0, gui::ports().share_text(text));
}
inline void show_number(gui::Window& w, int32_t id, int32_t n) { print(w, id, "%d", n); }
inline void show_money(gui::Window& w, int32_t id, int32_t n) { print(w, id, "%d $", n); }
inline void show_percent(gui::Window& w, int32_t id, int32_t n) { print(w, id, "%d %%", n); }
constexpr Colour kRed = 0xff;
void show_visible(gui::Window&, std::initializer_list<int32_t> ids, bool);
// The opinion of every group of guests, as faces. rating: int(int group)
template <class Rating> void show_ratings(gui::Window& w, int32_t id, const char* title, Rating rating) {
    for (int32_t group = 0; group < kGuestGroups; ++group) show_mood(w, id, group, rating(group), title);
}
void show_satisfaction(gui::Window&, int32_t id, bool has_goods, int32_t quality);
void show_helpers(gui::Window&, int32_t id, Company&, Role); // who wait in the headquarters; red when there is nobody
void show_portrait(gui::Window&, int32_t id, Employee&);
struct StrengthTexts { int32_t level, success, strength, health; };
void show_strength(gui::Window&, Company&, Role, const StrengthTexts&);     // of its guards, thugs or gangsters: what training has improved
void help(const char* file, int32_t title);                 // number of a phrase
void warn(int32_t phrase);                                  // a message
void warn(const char* text);
bool is_attackable(Building*, Person* guard = nullptr);     // or says why not
void leave_page();                                          // for the first one of the view
Company& own_company();
Restaurant* shown_rival();

void attach_text(gui::Window&, int32_t slider, int32_t text, const char* format);  // that shows the value of the slider
void set_text_of_button(gui::Window&, int32_t id, int32_t phrase);
void add_line(List&, const char* text, uint32_t value, uint32_t colour = 0);        // for choose_from_list()
Restaurant* restaurant_in(Building&);                       // of its owner; the owner must exist
City& played_city();
bool call_police(int32_t price);                            // to the shown restaurant; true: they come. Else the user knows why not

// ---- Prices that missions have changed. A reward and the punishment that is its opposite have the same number.
struct SpecialPrice {
    Reward own;                                             // for this only, once
    bool is_annoyance;                                      // may be free together with all others
    Reward half;                                            // this and others of its kind
    Punishment dear;                                        // the same

    int32_t of(int32_t price) const;
    void use_up() const;
};
constexpr SpecialPrice kOfficialPrice{Reward::None, true, Reward::None, Punishment::None};
constexpr SpecialPrice kPunkPrice{Reward::None, true, Reward::HalfPriceAnnoyance, Punishment::None};
constexpr SpecialPrice kWoodwormPrice{Reward::None, true, Reward::HalfPriceAnnoyance, Punishment::DearEverything};
constexpr SpecialPrice kStinkBombPrice{Reward::FreeStinkBombs, true, Reward::HalfPriceAnnoyance, Punishment::DearEverything};
constexpr SpecialPrice kRatPrice{Reward::FreeRats, true, Reward::HalfPriceAnnoyance, Punishment::DearEverything};
constexpr SpecialPrice kCockroachPrice{Reward::FreeCockroaches, true, Reward::HalfPriceAnnoyance, Punishment::DearEverything};
constexpr SpecialPrice kThugPrice{Reward::FreeThugAttacks, false, Reward::HalfPriceAttacks, Punishment::DearAttacks};
constexpr SpecialPrice kGangsterPrice{Reward::FreeGangsterAttacks, false, Reward::HalfPriceAttacks, Punishment::DearAttacks};
constexpr SpecialPrice kBombPrice{Reward::FreeBomb, false, Reward::None, Punishment::None};
constexpr int32_t kAttack = 5'000, kAbduction = 10'000, kBomb = 100'000, kBeating = 5'000;
Missions& user_missions();
bool pay_for_crime(Company&, int32_t price);                // or says that there is not enough money
int32_t talent_of(Company&, int32_t talent);                // of its leader
int32_t guard_wage(Company&);                               // for a day

// What the user can do to an employee of a competitor. The page of the staff and the one about a single employee have the same buttons.
void show_employee(gui::Window&, Employee&);                // name, age, wage, abilities now and later
void show_bribes(gui::Window&, Employee&, bool also_beating);
void ask_to_bribe(Employee&, int32_t answer);               // kBribeSkill to kBribeMotivation
void ask_to_beat_up();
bool ask_to_entice(Employee&);                              // false: he works for nobody
bool bribe(Employee&, int32_t answer);                      // false: no money
void send_to_beat_up(Person& thug, Restaurant&, Person& victim);
void tell_about(Person&, int32_t phrase);                   // that has room for his name
} // namespace pc2::sim
