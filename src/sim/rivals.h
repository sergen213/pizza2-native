#pragma once
// The computer players: what they feel, plan and do.
#include <span>
#include "sim/employee.h"
#include "sim/list.h"
#include "sim/person.h"
#include "sim/restaurant.h"
#include "sim/rival_mind.h"

namespace pc2::sim {
struct AdCampaign;
struct Building;
struct City;
struct Company;
struct Player;

// What a computer player can have in mind, named as in the original's log. Four of them are groups: choosing one leads to another
// choice among its members.
enum class Plan : int32_t {
    None = 0, Sleep = 1,
    Forget = 2,                                 // was for a restaurant that is gone
    Anything = 3,                               // group: the state of every computer player that is in business
    Branches = 4,                               // group
    BuyRestaurant = 5,
    ImproveRestaurant = 6,                      // group
    ImproveStaff = 7, Furnish = 8, InstructManager = 9, InventRecipe = 10, CheckRestaurants = 11, CheckStores = 12, CheckGuards = 13,
    GiveUpRestaurant = 14,
    Syndicate = 15,                             // group
    Annoy = 16, ManageGangsters = 17,
    Surroundings = 18,                          // group
    Advertise = 19, ImproveSecurity = 20, BribeMayor = 21, CheckHeadquarters = 22, CheckProtection = 23,
    CloseDown = 24,                             // the state of a player who has lost
};
// What became of a plan.
enum class Outcome : int32_t {
    Failed = 0,                                 // forgets it and sleeps
    Done = 1, NoMoney = 2,                      // both: forgets it
    TryAgain = 3,                               // as long as patience lasts
    GoOn = 4,
};
// A plan and what belongs to it.
struct Intention {
    static constexpr int32_t kNoRestaurant = -1;
    static constexpr int16_t kPatience = 5;
    int32_t restaurant;                         // id
    int32_t weight;                             // while choosing: how likely
    uint16_t player;                            // while choosing
    int16_t patience;                           // attempts that are left
    Plan plan;
};
static_assert(sizeof(Intention) == 0x10);

// What computer players do to others. Every kind has variants.
enum class Annoyance : int32_t { None = -1, Official = 1, Punks = 2, Vermin = 3, Gang = 4, Kidnapping = 5, Destruction = 6 };

// How a restaurant shall look. -1 leaves the choice to the computer player.
struct FurnishingOrder {
    int32_t style = -1;                         // 0..3, or Restaurant::kBare
    int32_t grade = -1, oven_grade = -1;        // 0..2: cheap to expensive
    int32_t colour = -1;                        // of furniture and walls
};

// The mind of one player. The user has one, too: his restaurants can be furnished and staffed automatically.
struct Rival : Object {
    static constexpr size_t kBytes = 0x168;
    static constexpr int kIntentions = 10, kRemembered = 4;
    int32_t& company_number() { return field<int32_t>(0x04); }
    int32_t& menu_review() { return field<int32_t>(0x08); }     // these three: from this hour on, counted since the start of the game
    int32_t& next_annoyance() { return field<int32_t>(0x0c); }
    int32_t& sleeps_until() { return field<int32_t>(0x18); }
    Ptr<Player>& player() { return field<Ptr<Player>>(0x30); }
    Ptr<Company>& company() { return field<Ptr<Company>>(0x34); }
    Intention* intentions() { return &field<Intention>(0x38); } // [kIntentions], the first one is next
    int32_t& is_computer() { return field<int32_t>(0xd8); }
    int32_t& exists() { return field<int32_t>(0xdc); }
    Annoyance& annoyance() { return field<Annoyance>(0xe0); }   // the one being prepared
    int32_t& annoyance_variant() { return field<int32_t>(0xe4); }
    int32_t& annoyance_attempts() { return field<int32_t>(0xe8); }
    int16_t& boldness() { return field<int16_t>(0xec); }        // 6 to 9 for each step of difficulty: spends money sooner
    uint16_t& automatic() { return field<uint16_t>(0xee); }     // copy of the company's
    Plan& state() { return field<Plan>(0xf0); }                 // Anything or CloseDown
    int16_t& anger() { return field<int16_t>(0xf4); }           // 0..100
    int32_t& cash() { return field<int32_t>(0xf8); }            // at the beginning of the turn
    int32_t (&given_up())[6][kRemembered] { return field<int32_t[6][kRemembered]>(0xfc); } // by city: positions of buildings that were not worth it
    int32_t& has_lost() { return field<int32_t>(0x15c); }
    int32_t& reserve() { return field<int32_t>(0x160); }        // money that flows into the cash of poor computer players

    void forget_intentions();
};

// In the list Restaurant::rivals().
struct NearbyWall { int32_t building, distance, unused; };       // a wall for posters: place in the city's list, distance on the map

// All computer players. They think on a thread of their own, one after the other.
struct Rivals : Object {
    static constexpr int kPlayers = 6;
    static constexpr int32_t kAll = -1;
    static constexpr int32_t kMostRestaurants = 20, kMostStations = 5;  // of a company; police stations of a city
    Shared<int32_t>& has_stopped() { return field<Shared<int32_t>>(0x04); }     // the thread
    Shared<int32_t>& pause_wanted() { return field<Shared<int32_t>>(0x08); }
    Shared<int32_t>& is_paused() { return field<Shared<int32_t>>(0x0c); }
    uint32_t& thread() { return field<uint32_t>(0x10); }
    int32_t& position() { return field<int32_t>(0x14); }        // in the thread's work, for error messages
    Shared<int32_t>& stop_wanted() { return field<Shared<int32_t>>(0x18); }
    Ptr<Object>& drawing() { return field<Ptr<Object>>(0x1c); } // the thread's own access to the display
    void* section() { return &field<uint32_t>(0x20); }
    Shared<int32_t>& is_thinking() { return field<Shared<int32_t>>(0x38); }
    Rival& rival(int32_t player) { return field<Rival>(0x3c + size_t(player) * Rival::kBytes); }
    Rival& rival_of(Company&);

    // --- Beginning and end: rivals_life.cpp
    void construct();                                           // starts the thread
    void destruct();                                            // waits until the thread has ended, but not for ever
    void load(Reader&);
    void save(Writer&);

    // --- The thread: rivals.cpp
    void start_game();
    void find_companies();                                      // after loading
    void sleep_at_start();
    void stop_thinking();                                       // waits until the thread rests, but not for ever
    void go_on_thinking();
    void step_aside(bool);                                      // called by the thread: the game may go on while it does something long
    void restart(Company&);                                     // with new money
    void give_from_reserve(Company&);
    void run();                                                 // the body of the thread
    void take_turn(int32_t player);
    void notice_state(int32_t player);                          // before a turn

    // --- Plans: rivals_plans.cpp
    void choose_plan(int32_t player);
    void choose_daily_plan(int32_t player);                     // when a mind decides everything else
    bool choose_among(std::span<const Plan>, Intention&);       // always true when nothing is possible
    bool choose_from_group(Intention&);                         // true: this is no group, or nothing is possible
    void rate(Plan, Intention&);
    void intend(int32_t player, Plan, int32_t restaurant, int32_t patience);
    void forget(int32_t player, int32_t position);
    void forget_plan(int32_t player, Plan, int32_t restaurant);
    void carry_out(int32_t player);
    Outcome sleep(int32_t player);
    void sleep_for(int32_t player, int32_t hours);
    Restaurant* restaurant(int32_t player, int32_t position, bool only_open);
    int32_t random_restaurant(int32_t player);                  // id

    // --- Restaurants, headquarters, warehouses and police stations: rivals_places.cpp
    Outcome buy_restaurant(int32_t player);
    bool give_first_restaurant(int32_t player, int32_t size, bool buy, int32_t style);
    int32_t open_restaurant(int32_t city, Building&, int32_t player, int32_t size, bool finished);  // id, or -1
    int32_t open_warehouse(int32_t city, Building&, int32_t company, int32_t size, bool finished);
    Restaurant* take_site(int32_t player, Building&, int32_t rent, int32_t price, bool buys);
    int32_t site_value(int32_t player, City&, Building&);
    Building* best_restaurant_site(int32_t player, City&, bool for_sale, int32_t& guests);
    Building* best_police_site(int32_t player, City&);
    Building* random_police_site(City&);
    Building* cheapest_site(int32_t company, City&, bool with_station);
    Building* cheapest_warehouse(int32_t company, City&);
    int32_t daily_costs(int32_t company);
    int32_t last_profits(Restaurant&, int32_t& sum, int32_t* each, int32_t most);   // of whole days; returns how many there are
    bool give_up_worst(int32_t player);
    void give_up(Restaurant&, bool at_once);
    void close_down(Company&);
    void change(Restaurant&, Restaurant::Change);
    Outcome enlarge_if_worthwhile(Restaurant&, SlotReport*);
    void enlarge(Restaurant&);
    void enlarge_if_crowded(Restaurant&);
    Outcome check_headquarters(int32_t player);
    void extend_headquarters(Company&, int32_t price, int32_t value);
    void found_headquarters(Company&, Building& site, int32_t price);
    void give_headquarters(Company&, City&, int32_t level);
    void build_headquarters(int32_t company, City&, Building&, int32_t level, bool finished);
    Outcome check_stores(int32_t player);
    Outcome supply(int32_t player, Restaurant&);
    Outcome improve_security(int32_t player);
    bool build_police_station(Company&, Building& site, int32_t price);
    void place_police(int32_t count);

    // --- Daily business: rivals_business.cpp
    bool bribe_mayor(int32_t player);
    bool raise_donation(int32_t player, int32_t step);          // the first time at once; then every day
    int32_t favourite_style(Restaurant&);                       // sets it, too
    void count_guests_nearby(Restaurant&, int32_t (&)[kGuestGroups][kSlots]);
    void choose_music(Restaurant&, SlotReport*);
    bool set_prices(Restaurant&);
    Outcome invent_recipe(int32_t player, Restaurant&);
    static int32_t menu_size(Company&);                         // most recipes
    Recipe& add_recipe(int32_t player, Restaurant&, int32_t group);
    Outcome invent_missing_recipe(int32_t player);
    bool choose_menu(int32_t player);
    bool review_menu(int32_t player);
    bool review_menu_daily(int32_t player);
    void remove_unused_recipes();
    Outcome check_restaurants(int32_t player);
    void fight_vermin(int32_t player);
    void work_hour(Restaurant&);
    Outcome advertise(int32_t player);
    bool improve_advertising(int32_t player, AdCampaign&);
    void share_advertising_money(int32_t player);
    void put_up_posters(int32_t player);
    std::vector<Building*> poster_walls(Restaurant&);           // free ones near it, the nearest first
    bool put_up_poster(int32_t player, Building& wall, int32_t restaurant);

    // --- Rooms: rivals_rooms.cpp, with the help of furnishing.h
    Outcome furnish(int32_t player, Restaurant&, FurnishingOrder);
    int32_t room_price(Restaurant&, FurnishingOrder);
    bool add_ovens(Restaurant&, int32_t count);

    // --- Staff: rivals_staff.cpp
    struct Candidate { int32_t city, applicant, ability; };     // applicant: id
    static constexpr int kCandidates = 10;
    void find_applicants(Restaurant&, Candidate (&)[kCandidates], int32_t profession);
    Shift* hire_best(Restaurant&, int32_t profession);
    void dismiss_all(Restaurant&);
    Outcome improve_staff(Restaurant&);
    bool plan_shifts(Restaurant&, SlotReport*);                 // true: somebody was hired or dismissed
    void replace_victim(Restaurant&, Person&);
    Outcome instruct_manager(int32_t player, Restaurant&);
    bool hire_guard(Company&);
    Outcome check_guards(int32_t player);
    bool place_guard(Company&, Restaurant&);
    bool withdraw_guard(Company&, Restaurant&);

    // --- The underworld: rivals_crime.cpp. Results of annoying somebody, as the original counts them:
    enum : int32_t { kNothing = 0, kSucceeded = 1, kNoMoney = 2, kNotNow = 3, kLater = 4 };
    void change_anger(int32_t player, int32_t change);
    void change_anger_of(int32_t company, int32_t change);      // only of computer players
    void anger_by_loss(int32_t company);
    Outcome manage_gangsters(int32_t player);
    bool hire_crook(Company&, Role);
    int32_t most_crooks(Company&, Role);
    float crook_price(Company&, Role);
    bool can_afford(Company&, int32_t price);
    int32_t cash_wanted(Company&, int32_t price);
    Outcome check_protection(int32_t player);
    int32_t hours_between_annoyances(int32_t player);
    Outcome annoy(int32_t player);
    int32_t commit(Company&, Restaurant&, Move::Sabotage);
    int32_t price_of(Company&, Restaurant&, Move::Sabotage);
    Restaurant* choose_victim(int32_t player);
    int32_t order_inspection(Company&, Restaurant&);
    int32_t order_inspection(Company&, Restaurant&, int32_t office);
    int32_t send_punk(Company&, Restaurant&);
    int32_t send_punks(Company&, Restaurant&);
    int32_t send_courier(Company&, Restaurant&, int32_t load);
    int32_t extort(Company&, Restaurant&);
    int32_t send_thugs(Company&, Restaurant&);
    int32_t kidnap(Company&, Restaurant&);
    int32_t destroy(Company&, Restaurant&);
    int32_t blow_up(Company&, Restaurant&, bool headquarters);
    bool remove_guards(Company&, Restaurant&);
    bool send_gangster(Company&, Restaurant&);
    bool send_gangster(Company&, Building& headquarters);
    bool send_thug(Company&, Restaurant&);

    // --- Somebody who decides for a computer player: rival_mind.cpp and rival_mind_moves.cpp
    bool mind_takes_turn(int32_t player);                       // false: nobody does
    void forget_minds();                                        // from any thread; the players' own thread does it before the next turn
    MindView view_for(int32_t player);
    MoveResult make_move(int32_t player, const Move&);
    std::string why_not(int32_t player, Move::Kind);            // empty: possible
    std::string why_not(int32_t player, Move::Sabotage);
};
} // namespace pc2::sim
