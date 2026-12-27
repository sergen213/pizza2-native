#pragma once
// A town with its houses, people, officials, taste and prices.
#include "sim/building.h"
#include "sim/city_file.h"
#include "sim/employee.h"
#include "sim/list.h"
#include "sim/stream.h"
#include "sim/warehouse.h"

namespace pc2::sim {
struct Company;
struct Ingredient;
struct Restaurant;

// Somebody who looks for work.
struct Applicant { Ptr<Employee> employee; int32_t place; };
// The men of one police station on their way to a restaurant.
struct PoliceSquad {
    static constexpr int32_t kActive = 1, kNone = -1;
    int32_t state;
    int32_t restaurant;                                             // id
    int32_t officers, killed, returned;
    uint8_t unused_14;                                              // set to 0 at the start and the end of a raid, and saved
    uint8_t has_station;
};
static_assert(sizeof(PoliceSquad) == 0x18);
// Reasons for a building site.
enum class Work : int32_t { Restaurant = 1, PoliceStation = 2, Warehouse = 3, Headquarters = 4, OtherBuilding = 5, Change = 6, Demolition = 7 };
enum class RaidResult : int32_t { AllKilled = 1, Over = 2 };
enum class Office : int32_t { Hygiene = 0, Labour = 1, Trade = 2 }; // whose officials inspect restaurants
constexpr int kOffices = 3;
enum class CityEvent : int32_t { MayorVisits = 0, RestaurantMedals = 1, RoomMedals = 2, BuildingsArranged = 3 };

struct ClickTarget {
    enum Kind : uint8_t { Nothing, Person, Building } kind;
    Ptr<Object> object;
};
static_assert(sizeof(ClickTarget) == 8);

struct City : Object {
    static constexpr uint32_t kBytes = 0x1158;
    static constexpr int kCompanies = 6, kSuppliers = 5, kSquads = 5, kFavourites = 6, kGuestGroups = 8;
    static constexpr int32_t kNobody = -1;

    CityFile& file() { return field<CityFile>(0x04); }
    float& rents() { return file().rents; }                                 // factor
    float& price_level() { return file().prices; }
    float& wealth() { return file().income; }
    int32_t& taste(int32_t kind, int32_t group) { return file().kind_taste[kind - 1][group]; } // kind of ingredient, from 1
    int32_t& special() { return file().special; }                           // rule of a mission
    const char* short_name() { return file().short_name; }
    int32_t& population() { return file().population; }
    int32_t* share() { return file().share; }                               // of each group of guests in the population, percent
    // Midday temperature of a quarter of the year. The original reads the lowest byte of an integer in most places.
    int8_t noon_temperature(int quarter) { return int8_t(file().noon_temperature[quarter]); }
    int32_t* music_taste(int music) { return file().music_taste[music]; }   // how much every group of guests likes it, 0..8
    int32_t* furniture_taste(int style) { return (&file().simple_taste)[style]; } // the same, in the order of the file
    int32_t& number() { return field<int32_t>(0xc1c); }
    // The next ones are arrays by number of the company.
    int32_t* headquarters_level() { return &field<int32_t>(0xc20); }
    int32_t (&official_consent())[kCompanies][4] { return field<int32_t[kCompanies][4]>(0xc38); }  // percent: does the Office come when the company calls it?
    int32_t* police_attention() { return &field<int32_t>(0xc98); }          // percent; lower: raided first
    int32_t* police_donations() { return &field<int32_t>(0xcb0); }          // every day
    static constexpr int32_t kUsualMayorFavour = 60;
    int32_t* mayor_favour() { return &field<int32_t>(0xcc8); }              // percent
    int32_t (&events())[4][kCompanies] { return field<int32_t[4][kCompanies]>(0xce0); } // by CityEvent, since the start
    int32_t* official_favour() { return &field<int32_t>(0xd40); }           // percent; lower: inspected more often
    struct Violations { int32_t own, all; };
    static constexpr int kViolations = 6;
    Violations* violations() { return &field<Violations>(0xd58); }          // found by officials, by kind 1..6 less one
    struct Inspections { int32_t all, ordered, with_violation; };
    Inspections* inspections_by_place() { return &field<Inspections>(0xd88); }  // [kOffices]: labour, hygiene, trade
    Inspections& inspections(Office);
    uint32_t* mayor_donations() { return &field<uint32_t>(0xdac); }         // every day
    int32_t& warehouses_built() { return field<int32_t>(0xdc4); }
    Supplier* suppliers() { return &field<Supplier>(0xdc8); }
    Ptr<Map>& map() { return field<Ptr<Map>>(0xfa8); }                      // nullptr: not loaded
    List& buildings() { return field<List>(0xfac); }
    List& applicants() { return field<List>(0xfc8); }                       // of Applicant
    int32_t (&favourites())[kGuestGroups][kFavourites] { return field<int32_t[kGuestGroups][kFavourites]>(0xfe4); } // numbers of ingredients
    int32_t& unused_10a4() { return field<int32_t>(0x10a4); }               // always 0, and saved
    Ptr<Object>& small_picture() { return field<Ptr<Object>>(0x10a8); }
    int32_t& people_killed() { return field<int32_t>(0x10ac); }
    int32_t& gangsters_jailed() { return field<int32_t>(0x10b0); }
    int32_t& employees_killed() { return field<int32_t>(0x10b4); }          // of restaurants
    int32_t& fire_bombs() { return field<int32_t>(0x10b8); }
    int32_t& event() { return field<int32_t>(0x10bc); }                     // 0..7, the next or present one in the stadium
    int32_t& hours_to_event() { return field<int32_t>(0x10c0); }            // 0 or less: it runs
    int32_t& police_stations() { return field<int32_t>(0x10c4); }
    static constexpr int32_t kLeastHoursToFashion = 48, kMostHoursToFashion = 192, kLeastHoursToChange = 24, kMostHoursToChange = 96;
    int32_t& hours_to_fashion() { return field<int32_t>(0x10c8); }          // until taste changes
    int32_t& hours_to_change() { return field<int32_t>(0x10cc); }           // until buildings and trends change
    PoliceSquad* squads() { return &field<PoliceSquad>(0x10d0); }
    int32_t& contest_group() { return field<int32_t>(0x1148); }             // of guests, who judge the running baking contest
    int32_t& contest_hours() { return field<int32_t>(0x114c); }             // that are left
    int32_t& contest_prize() { return field<int32_t>(0x1150); }
    int32_t& contest_duration() { return field<int32_t>(0x1154); }

    // --- Beginning: city_beginning.cpp
    void create(char* file_name);                                           // without extension
    void create(Reader& saved);                                             // from a saved game
    void create_buildings();                                                // from the pictures on the map
    void populate(int32_t population, int32_t gangsters);
    void load(Reader&);                                                     // city_load.cpp
    void find_stations();
    void load_small_picture();

    // --- Buildings and what they cost: city_prices.cpp
    List* buildings_of(BuildingType, Building* except, bool for_sale);      // with an address. The caller deletes the lists
    List* phoning_buildings();
    List* empty_restaurants();
    List* empty_warehouses();
    struct Neighbourhood { int32_t residences = 0, others = 0; bool has_station = false; };
    Neighbourhood neighbourhood(Building&);
    struct Quote { int32_t rent = 0, price = 0, conversion = 0; bool has_station = false; }; // rent and price 0: not to be had this way
    Quote quote(Building&, Work, int32_t company);                          // price: everything together
    int32_t resale_value(Building&, int32_t size);
    int32_t extension_cost(Work, int32_t level);

    // --- People for a purpose: city_beginning.cpp
    Person* send_to(Restaurant&, Role);                                     // is there at once
    Person* start_explosion(int32_t kind, Building&);
    bool send_exterminator(int32_t kind, Restaurant&);                      // 1: a cheap one, who always comes; false: too expensive
    void send_cleaner(Restaurant&);
    void send_flyer_boy(Restaurant&);
    static void call_flyer_boy_home(Restaurant&);

    // --- People who look for work: employee.cpp
    Applicant* add_new_applicant(Profession);                               // Any: one of the four
    Applicant* find_applicant(const Employee*);
    int32_t count_applicants(Profession);
    List* applicants_for(Profession);                                       // the caller deletes the list; nullptr: nobody
    bool remove_applicant(Employee*);                                       // may bring another one
    void dismiss_applicant(Applicant*);                                     // for ever, and deletes the entry

    // --- Buildings: city_buildings.cpp
    Building* random_building(BuildingType, Building* except, bool for_sale);
    int32_t id_of(Building*);
    Building* building(int32_t position_or_id);
    Building* building_at(int32_t place);                                   // on the map, nullptr: none
    int32_t position_of(Building*);                                         // -1: not here
    void list_places(List& to);                                             // of ListEntry, for the player to choose one
    int32_t count(BuildingType);                                            // also those that are going to be one
    Building* nearest_department_store(Building&);
    List* buildings_near(Map&, BuildingType, Node&, int32_t radius, int32_t for_sale);  // the caller deletes the list. Radius 0: that of each advertising
    List* advertised_restaurants(int32_t group, int32_t x, int32_t y);      // whose advertising reaches this place; the caller deletes the list
    int32_t guests_near(Building&, int32_t radius);                         // how often guests plan to be there
    int32_t guests_by_day(Building&, int32_t (&counts)[kGuestGroups][Person::kTimeZones]); // plans of guests in the neighbourhood; returns the sum
    void set_owner(Building&, int32_t company);
    // A building site, or at once another building. Returns the size of an empty restaurant that was taken over, else 0.
    int32_t start_work(Building&, Work, int32_t company, BuildingType, int32_t sprite);
    void rebuild_as(Building&, BuildingType);                               // one that looks like another one of the type
    BuildingType missing_type(bool for_whole_city);                         // what the city needs next
    void develop(int32_t company, bool better);                             // builds something that brings guests, or takes it away; kNobody: anywhere
    void move_guests();                                                     // some get other places to go
    void show_signs(bool on, Building&, Company&);
    void show_poster(bool on, Building&, Company&);

    // --- All buildings together: city_visits.cpp
    struct PosterDistance { int32_t position, distance, unused; };          // in buildings(); on the map
    void strike_off(Person&);                                               // from the lists of all visitors
    // after loading: tells people in which list they are, and forgets ids without a person
    void list_visitors();
    List* posters_from(Building&);                                          // of PosterDistance on the game's heap; the caller deletes everything

    // --- Suppliers: city_suppliers.cpp
    void create_suppliers();
    Supplier* supplier(int32_t index);
    int32_t index_of(const Supplier*);                                      // kSuppliers - 1 for the last one and for unknown ones
    void send_suppliers(Warehouse&, Building& from);

    // --- Taste: city_taste.cpp
    int32_t trend_appeal(uint8_t ingredient);
    int32_t appeal(bool completely, uint8_t group, Ingredient&, int32_t& trend, int32_t& favourite);
    int32_t kind_appeal(int32_t group, int32_t kind);
    int32_t style_taste(int32_t group, int32_t style);
    void adopt_favourites(int32_t company);
    void raise_favourite(int32_t group, int32_t ingredient);
    void new_trend(int32_t company);
    void new_kind_taste(int32_t group);
    int32_t swap_style_taste(int32_t group, int32_t not_this, int32_t taste);
    void change_fashion();

    // --- Mayor, officials, prizes: city_authorities.cpp
    int32_t best_sponsor();
    int32_t smallest_sponsor();
    void donate_to_mayor(int32_t company, uint32_t amount);
    void pay_mayor_donations();
    void update_mayor_favour();
    void send_mayor();
    void send_official();
    // order: -1 for unscheduled ones; client: the company that ordered it or kNobody
    void finish_inspection(Office, Restaurant&, int32_t order, int32_t client);
    int32_t inspection_share(int32_t company);                              // percent
    void award_medals();
    int32_t event_count(CityEvent, int32_t company);                        // kNobody: all companies
    void start_contest();
    void finish_contest();

    // --- Police: city_police.cpp
    void set_police_donation(int32_t company, int32_t amount);
    void pay_police_donations();
    void station_built(int32_t number);
    void open_stations(Building* newest);
    int32_t police_strength(int32_t& light, int32_t& medium, int32_t& heavy); // officers in all, and with which weapons
    int32_t police_share(int32_t company);                                  // percent of the raids
    int32_t police_attention_now(int32_t company);
    void raid_for_gangsters(Restaurant&);
    void raid_stockroom(Restaurant&);
    bool raid(Restaurant&);
    void end_raid(RaidResult, int32_t squad);
    void send_police(Job, Building& target, Building& restaurant, int32_t squad);

    // --- Time: city_time.cpp
    void work_hour(int32_t hour);
    void work_day(bool year_ends);
    int32_t temperature();
    void plan_event();
    void start_event();
    const char* event_name();
    int32_t event_interest(int32_t group);                                  // of a group of guests: percent who will come
    void headquarters_finished(int32_t company);
    Person* add_people(int32_t count, Role, int32_t look);                  // returns the last one
    void add_applicant(Employee*);
    Applicant* applicant(int32_t position, int32_t* id);
    void start_plane(int32_t company);

    // --- Beginning and end: city_life.cpp
    void propose_settings();
    void start_rival(Company&);
    void save(Writer&);
    void destroy();

    // --- Clicks at a place of the view: city_click.cpp
    ClickTarget target_at(Point in_view);
    void people_at(List& found, Point in_view);                             // adds ClickTargets on the game's heap
    void buildings_at(List& found, Point in_view);                          // by the rectangles of their pictures

private:
    int32_t* trends_and_music() { return &field<int32_t>(0xc8); }           // CityFile::trend and what follows it, see trend_of()
    int32_t* taste_table() { return &field<int32_t>(0x280); }               // CityFile::kind_taste and what follows it, see kind_appeal()
    int32_t& trend_of(int32_t kind);
    bool start_raid(Restaurant&, Job);
    void balance_applicants();
    void attract_underworld();
    void finish_work(Building&);
    void add_station(Building&);
    void build_like(Building&, BuildingType, Building& model);
    void change_signs(bool on, Building&, const char* colour_name, int32_t colour, const char* logo_name, int32_t logo);
};
// Functions of the original's city that need no city.
Restaurant* best_restaurant(int32_t group);                                 // -1: for all groups together. nullptr: none is good
Restaurant* best_room();
Building* favourite_of(Person&, List& restaurants);
bool uses_supplier(int32_t supplier, int32_t company);
void collect_customers(List& to, int32_t supplier);                         // warehouses
} // namespace pc2::sim
