#pragma once
#include "sim/city.h"
#include "sim/player.h"

namespace pc2::sim {
struct Advertising;
struct GameSettings;

// What the daily life of a city needs from parts of the game that are not native yet. CityPorts is for its beginning.
class CityWorkPorts {
public:
    // Buildings
    virtual void share_guests(Building&) = 0;                               // some guests of other buildings of the type come here from now on
    virtual void leave_page_of(Building&) = 0;                              // if the player looks at the page of this building site
    virtual void refresh_small_map() = 0;
    // Advertising
    virtual int32_t radius(Advertising&) = 0;
    virtual int32_t attraction(Advertising&, int32_t company, int32_t group) = 0;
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
    virtual int32_t staff_in(Company&, Role) = 0;
    virtual int32_t colour_index(Company&) = 0;
    // Computer players
    virtual void was_inspected(int32_t company) = 0;                        // because somebody ordered it
    virtual void extension_done(Restaurant&) = 0;
    virtual void give_headquarters(Company&, City&, int32_t level) = 0;
    virtual void give_restaurant(int32_t company, int32_t size, int32_t is_built, int32_t interior) = 0;
    // People
    virtual void add(Person&) = 0;                                          // to the game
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
    ~CityWorkPorts() = default;
};
void set_city_work_ports(CityWorkPorts&);
CityWorkPorts& city_work_ports();
} // namespace pc2::sim
