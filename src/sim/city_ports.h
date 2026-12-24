#pragma once
#include "sim/city.h"
#include "sim/player.h"
#include "sim/warehouse.h"

namespace pc2::sim {
struct Advertising;
struct GameSettings;
struct Recipe;

// What the city needs from parts of the game that are not native yet.
class CityPorts {
public:
    // Buildings
    virtual int32_t x_of(Building&) = 0;                                    // of its middle, on the map
    virtual int32_t y_of(Building&) = 0;
    virtual bool can_be_bought(Building&) = 0;
    virtual bool looks_like_empty_restaurant(Building&) = 0;
    virtual int32_t size_of(Building&) = 0;                                 // 0..2, -1: buildings without sizes
    virtual void evict(Building&) = 0;                                      // everybody inside
    virtual void put_owner(Building&, Map&, int32_t company) = 0;
    virtual void change(Building&, BuildingType, int32_t sprite) = 0;
    virtual void save(Building&, Writer&) = 0;
    virtual List* buildings_of(City&, BuildingType, Building* except, bool for_sale) = 0;  // the caller deletes the list
    virtual void share_guests(Building&) = 0;                               // some guests of other buildings of the type come here from now on
    virtual void leave_page_of(Building&) = 0;                              // if the player looks at the page of this building site
    virtual void refresh_small_map() = 0;
    // Maps
    virtual Point place(Map&, int32_t cell) = 0;
    virtual int32_t distance(Map&, Node& from, Node& to) = 0;
    virtual int32_t id_of(Map&) = 0;                                        // in saved games
    virtual void run_animation(Object& set, int32_t animation, int32_t sequence) = 0;
    virtual void stop_animation(Object& set, int32_t animation) = 0;
    // Advertising
    virtual int32_t radius(Advertising&) = 0;
    virtual int32_t attraction(Advertising&, int32_t company, int32_t group) = 0;
    virtual void place_plane(int32_t plane, double x, double y, int32_t direction) = 0;
    virtual Box plane_box(int32_t plane) = 0;                               // of its picture, seen from its place
    virtual Point view_size() = 0;
    // Restaurants, warehouses and companies
    virtual int32_t rating(Restaurant&, int32_t group) = 0;                 // with advertising; -1: all groups together
    virtual int32_t room_rating(Restaurant&) = 0;
    virtual int32_t violation(Restaurant&, Office) = 0;                     // 0: none
    virtual void reopen(Restaurant&) = 0;
    virtual void refresh(Restaurant&) = 0;
    virtual int32_t open_restaurant(City&, Building&, Company&) = 0;        // returns its position
    virtual int32_t open_warehouse(City&, Building&, Company&) = 0;
    virtual double best_pizza_price(City&, int32_t group) = 0;              // that this group likes to pay
    virtual void favourite_ingredients(Company&, int32_t& first, int32_t& second) = 0;
    virtual int32_t favourite_kind(Company&) = 0;                           // of ingredients, 1..6, or 0
    virtual bool pay_police(Company&, float amount) = 0;                    // false: it cannot
    virtual bool pay_mayor(Company&, float amount) = 0;
    virtual void earn_prize(Company&, float amount) = 0;
    virtual void lose_official_favour(Company&) = 0;
    virtual int32_t contest_rating(Company&, int32_t group) = 0;            // of its recipe
    virtual int32_t staff_in(Company&, Role) = 0;
    virtual int32_t colour_index(Company&) = 0;
    // Computer players
    virtual void was_inspected(int32_t company) = 0;                        // because somebody ordered it
    virtual void extension_done(Restaurant&) = 0;
    virtual void give_headquarters(Company&, City&, int32_t level) = 0;
    virtual void give_restaurant(int32_t company, int32_t size, int32_t is_built, int32_t interior) = 0;
    // People
    virtual Person* new_person(City&, Role, int32_t look) = 0;
    virtual void add(Person&) = 0;                                          // to the game
    virtual void name_at_random(Person&, int32_t look) = 0;
    virtual void name_with_role(Person&) = 0;
    virtual int32_t unemployed(Role) = 0;
    virtual void visit(Person&, Restaurant&, int32_t purpose) = 0;          // an Office, or kMayor
    static constexpr int32_t kMayor = 0x0c;
    virtual void appear_at(Person&, Building&) = 0;
    virtual void set_state(Person&, State) = 0;
    virtual void set_job(Person&, Job) = 0;
    virtual void carry_goods(Person&) = 0;
    virtual void take_weapon(Person&) = 0;
    virtual void go_to_event(Person&) = 0;
    virtual void end_event(Person&) = 0;
    virtual List* free_guests() = 0;                                        // the caller deletes the list
    virtual void send_travelling(int32_t guests) = 0;
    // Those who look for work, by profession
    virtual int32_t applicants(City&, int32_t profession) = 0;
    virtual void new_applicant(City&, int32_t profession) = 0;
    virtual void remove_applicant(City&, Employee&) = 0;                    // may bring a new one
    virtual void remove(Employee&) = 0;                                     // from the game
    // Texts, messages, windows and sound
    virtual const char* supplier_name(int32_t index) = 0;                   // three for each grade
    virtual const char* event_name(int32_t event) = 0;
    virtual GameSettings& settings() = 0;
    virtual Medal* new_medal() = 0;                                         // of this year
    virtual void announce_medal(MedalKind, Restaurant&) = 0;
    virtual void announce_contest_winner(Company&) = 0;
    enum class Mission : int32_t {
        PoliceStationBuilt = 0, HeadquartersExtended = 1, HeadquartersBuilt = 2, RestaurantChanged = 0x0c, WarehouseExtended = 0x0d,
        WarehouseBuilt = 0x0e, LargestRestaurant = 0x10, RestaurantBuilt = 0x11, MedalWon = 0x13,
    };
    virtual void count_mission(Mission) = 0;                                // of the player at this computer
    virtual void start_mission(Mission) = 0;
    enum class Page { Donations, Headquarters, Contest };
    virtual void refresh(Page) = 0;
    enum class Comment { BuildingDone, NothingFound, ViolationFound };
    virtual void say(Comment) = 0;
    virtual void play_siren() = 0;
    virtual void destroy(Object&) = 0;                                      // by its own class
protected:
    ~CityPorts() = default;
};
void set_city_ports(CityPorts&);
CityPorts& city_ports();
} // namespace pc2::sim
