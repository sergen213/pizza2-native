#pragma once
// Somebody in the town or in a house: guests, staff, criminals, officials and vermin.
#include "sim/list.h"
#include "sim/map.h"

namespace pc2::sim {
struct Building;
struct Company;
struct Restaurant;
struct Figure;
class Reader;
class Writer;
enum class Weapon : int32_t { Light = 1, Medium = 2, Heavy = 3 };     // of a gangster, guard or policeman
enum class Profession : uint8_t;

// What somebody is, named as in the game's texts.
enum class Role : int32_t {
    Kid = 0, Teen, Student, Lout, Yuppie, BigShot, Gothic, Tourist, LastGuest = Tourist, // the eight groups of guests
    Official = 0x0a, FatMan, Supplier, Policeman, Cleaner, Celebrity, JobSeeker, Cook, Manager, Waiter, ErrandBoy,
    Punk = 0x16, Guard, Mayor, Unused19, Rat = 0x1a, Cockroach, Woodworm, Gangster, Thug,
    Courier = 0x1f,                                                         // brings vermin and bombs to competitors
    Exterminator, CelebrityGuest, FlyerBoy,
    Resident = 0x23,                                                        // no name in the game; stays in his building
    Applicant = 0x25,                                                       // the first of four figures of job seekers, by profession
    Angel = 0x29, Devil,                                                    // figures of guards and gangsters who are dead
    Graffiti = 0x2b, Graffiti2, StinkBomb, Explosion, Bomb,                 // not people, but objects with a figure
};

constexpr int kGuestGroups = 8;

// What somebody does at the moment. Every role goes its own way through these; the role's function decides.
enum class State : int32_t {
    Strolling = 1,          // looks for a pizzeria
    Travelling = 2,         // to the building `aim`
    Walking = 3, AtBuilding = 4,
    Deciding = 5, GoingToExit = 6, AtExit = 7, GoingToWork = 8, LeavingTable = 9,
    Working = 0x0a,
    WaitingForPizza = 0x0b, GoingToGuest = 0x0c, WaitingForWaiter = 0x0d, Baking = 0x0e, Serving = 0x0f, PuttingDown = 0x10, Eating = 0x11,
    Harassing = 0x12, AfraidOfGangsters = 0x13, FoundNothing = 0x14, ClosingSoon = 0x15, PlacingBomb = 0x16, Sabotaging = 0x17,
    Arrived = 0x18, Gnawing = 0x19, WaitingForCourier = 0x1a, EatingFurniture = 0x1b, Inspecting = 0x1c, LeavingBuilding = 0x1d,
    AwardingStar = 0x1e, DeadVermin = 0x1f, Spraying = 0x20, LookingForVermin = 0x21, DoneSpraying = 0x22, Sprayed = 0x23, Fleeing = 0x24,
    Abducted = 0x25, Threatening = 0x26, Smashing = 0x27, Pursuing = 0x28, OnGuard = 0x29, Caught = 0x2a, BeingSearched = 0x2b, Fighting = 0x2c,
    Dying = 0x2d, Gone = 0x2e, // Gone: is removed at the next opportunity
    FightOver = 0x2f, CollectingPizza = 0x30, Exploding = 0x31, Exploded = 0x32, Cleaning = 0x33, Unloading = 0x34, Pausing = 0x35,
    NothingFound = 0x36, PoliceDeciding = 0x37, Surrendered = 0x38, LedAway = 0x39, AmbushOutside = 0x3a, DefenceOutside = 0x3b, Bursting = 0x3c,
    TooCold = 0x3d, InWait = 0x3e, Beating = 0x3f,
};

// Why somebody visits a place.
enum class Job : int32_t {
    None = -1, Harass = 1, PlantBomb = 2, HuntVermin = 2, ReleaseRats = 3, FillStock = 4, BlowUpHeadquarters = 5, Fight = 6, ReleaseCockroaches = 7,
    DeliverPizza = 8, ReleaseWoodworms = 9, EatFurniture = 0x0a, Wander = 0x0b, Inspect = 0x0c, PlantStinkBomb = 0x0d, Abduct = 0x0e,
    SmashFurniture = 0x0f, FrightenGuests = 0x10, PlantFireBomb = 0x11, Protect = 0x12, LeaveCity = 0x13, RaidGangsters = 0x16, RaidAll = 0x17,
    DeliverStock = 0x18, RaidStockroom = 0x1b, DemandProtectionMoney = 0x19, CollectProtectionMoney = 0x1a, BeatUp = 0x1c, BlowUpWarehouse = 0x1d,
};

// What somebody does when he arrives at a building outside.
enum class Errand : int32_t {
    None = 0, Visit = 1, Report = 2, GoHome = 3, CollectStock = 4, Stay = 5, FollowPlan = 6, LeaveCity = 7, HandOverPizza = 8,
    Warehouse = 9, Disappear = 0x0a, JoinRaid = 0x0b, AttackHeadquarters = 0x0c, Holiday = 0x0d,
};

// Wishes, complaints and signs above the head. The number decides the picture.
enum class Bubble : int16_t {
    None = -1, Hungry = 0, GaveUp = 1, WantsWaiter = 2, NoWaiterCame = 3, Mayor = 4, WantsPizza = 5, NoPizzaCame = 6, Served = 7,
    Verdict = 8, Empty = 9, NoIngredients = 0x0a, Fading = 0x0b, SawGangster = 0x0c, NoWaiter = 0x0d /* never shown, like the next one */,
    NoCook = 0x0e, NoChair = 0x0f, FetchesStock = 0x10, OnThePhone = 0x11,
    OffDuty = 0x12, Dismissed = 0x13, Disgusted = 0x14, CarriesParcel = 0x15, PizzaIsComing = 0x16, HygieneOfficial = 0x17, LabourOfficial = 0x18,
    TradeOfficial = 0x19, HygieneOfficialInside = 0x1a, LabourOfficialInside = 0x1b, TradeOfficialInside = 0x1c, Abducted = 0x1d,
    Frightened = 0x1e, TooCold = 0x1f, FearsBomb = 0x20 /* never shown */, InTraining = 0x21, CarriesBomb = 0x22, ClosingSoon = 0x23, Exhausted = 0x24,
    Bribed = 0x25, Unmotivated = 0x26, InTreatment = 0x27,
};
// The pictures of the signs, in the order of their animation file, which names them. The clocks have 16 pictures, the bar has 18.
enum class Sign : int16_t {
    None = -1, NobodyThere = 0x10, NoCook = 0x11, NoWaiter = 0x12, Bomb = 0x18, HungryClock = 0x19, HungryClockEnds = 0x28, GivesUp = 0x29, Telephone = 0x2a,
    ErrandBoy = 0x2b,
    Parcel = 0x2f, WaiterClock = 0x3f, WaiterClockEnds = 0x4e, NoWaiterCame = 0x4f, PizzaClock = 0x50, PizzaClockEnds = 0x5f, NoPizzaCame = 0x60,
    FearsVermin = 0x61, FearsGangster = 0x62, FearsBomb = 0x63, DislikesPunks = 0x64, DislikesPizza = 0x65, DislikesFurniture = 0x66, DislikesMusic = 0x67,
    DislikesStaff = 0x68, TooCold = 0x6a, NoChair = 0x6c, Best = 0x6d, VeryGood = 0x6e, Good = 0x6f, Fair = 0x70, Poor = 0x71, Worst = 0x72,
    Unmotivated = 0x74, Ill = 0x75, InTraining = 0x76, InTreatment = 0x77, Bribed = 0x78, NoIngredients = 0x79, OffDuty = 0x7a, Dismissed = 0x7b,
    TradeOfficial = 0x7d, LabourOfficial = 0x7e, HygieneOfficial = 0x7f, TradeOfficialInside = 0x80, LabourOfficialInside = 0x81, HygieneOfficialInside = 0x82,
    Arrested = 0x86, Pays = 0x87, FullBar = 0x88, EmptyBar = 0x99, ClosingSoon = 0x9a,
};

// What sets the countdown of 0x504a90. Its length depends on the role.
enum class Countdown : int32_t {
    UntilHungry = 0, Search = 1, GiveUp = 2, ForWaiter = 3, ForPizza = 4, ShowVerdict = 5, Eat = 6, ShowComplaint = 7, OnThePhone = 8, PizzaIsComing = 9,
};

// Special situations that take precedence over the ordinary course of things.
enum class Condition : int32_t {
    None = -1, Abducted = 1, Bribed = 2, Striking = 3, WasHit = 4, Dodging = 5, Arrested = 6, OnHoliday = 10,
    Dismissed = 11,                                                         // the work of a flyer boy is done
    Unavailable = 12,                                                       // computer players look for it; nothing known sets it
};

constexpr Point kFeet{0xa0, 0xd0};                              // from a figure's position to the place where it stands

struct Person : Object {
    static constexpr uint32_t kBytes = 0x16c;
    static constexpr int kTimeZones = 8, kCompanies = 6, kNameBytes = 0x20;

    char* name() { return &field<char>(0x04); }
    int32_t& look() { return field<int32_t>(0x24); }            // the lowest bit is the sex
    int32_t& city() { return field<int32_t>(0x28); }
    int32_t& expected_rating() { return field<int32_t>(0x2c); }         // least attraction of a pizzeria, percent
    Role& role() { return field<Role>(0x30); }
    int32_t& guest_group() { return field<int32_t>(0x34); }           // whose taste he has
    State& state() { return field<State>(0x38); }
    int32_t& time_zone() { return field<int32_t>(0x3c); }       // of the plan, -1 = none yet
    Bubble& bubble() { return field<Bubble>(0x40); }
    int32_t& countdown() { return field<int32_t>(0x44); }
    int32_t& countdown_start() { return field<int32_t>(0x48); }
    int32_t& searching() { return field<int32_t>(0x4c); }
    int32_t& employee() { return field<int32_t>(0x50); }        // id of the personal file
    int32_t& found() { return field<int32_t>(0x54); }           // a pizzeria
    int32_t& squad() { return field<int32_t>(0x58); }           // of a policeman
    int32_t& regular_of() { return field<int32_t>(0x58); }      // the only company a guest visits, or -1
    int32_t& opinion(int company) { return field<int32_t>(0x5c + size_t(company) * 4); } // -100..100
    int32_t& inside() { return field<int32_t>(0x74); }          // a restaurant
    Role& next_role() { return field<Role>(0x78); }       // 0 = stays
    static constexpr Role kSameRole{};
    int32_t& until_slot() { return field<int32_t>(0x7c); }      // staff: when the shift ends or the way home begins, or kNoSlot
    static constexpr int32_t kNoSlot = 0xff, kLoadedGait = 0x10;        // with a tray or goods
    uint8_t& off_duty() { return field<uint8_t>(0x80); }
    uint8_t& sent_away() { return field<uint8_t>(0x81); }
    int32_t& facing() { return field<int32_t>(0x84); }          // guests: direction of the chair
    int32_t& alarm() { return field<int32_t>(0x84); }           // guards and policemen: importance of the target, -1 = none
    int32_t& goal() { return field<int32_t>(0x88); }           // tile, direction or place in the store room, as the job needs
    int32_t& target() { return field<int32_t>(0x8c); }          // piece of furniture, person or company
    Errand& errand() { return field<Errand>(0x90); }
    int32_t& pause() { return field<int32_t>(0x94); }           // steps, -1 = none
    int32_t& counter() { return field<int32_t>(0x98); }
    int32_t& verdict() { return field<int32_t>(0x9c); }         // picture shown after the meal
    int32_t& has_plan() { return field<int32_t>(0xa0); }        // guests: another place in every time zone
    Job& job() { return field<Job>(0xa4); }
    static constexpr int32_t kFullHealth = 100;
    int32_t& health() { return field<int32_t>(0xa8); }
    int32_t& victim() { return field<int32_t>(0xac); }          // gangsters. For guests:
    int32_t& last_rating(int company) { return field<int32_t>(0xac + size_t(company) * 4); }
    Ptr<Map>& map() { return field<Ptr<Map>>(0xc4); }
    Ptr<Figure>& figure() { return field<Ptr<Figure>>(0xc8); }
    Ptr<Building>& home() { return field<Ptr<Building>>(0xcc); }
    Ptr<Building>& aim() { return field<Ptr<Building>>(0xd0); }
    Ptr<Building>& plan(int zone) { return field<Ptr<Building>>(0xd4 + size_t(zone) * 4); }
    Ptr<Building>& pizzeria() { return field<Ptr<Building>>(0xf4); } // where he is or goes
    Ptr<Node>& destination() { return field<Ptr<Node>>(0xf8); }
    Ptr<Building>& building() { return field<Ptr<Building>>(0xfc); }
    Ptr<Building>& assignment() { return field<Ptr<Building>>(0x100); }
    uint8_t& hidden() { return field<uint8_t>(0x104); }         // in a building
    Condition& condition() { return field<Condition>(0x108); }
    int32_t& partner() { return field<int32_t>(0x10c); }        // id of the other person. Officials: office. Policemen: weapon
    int32_t& hired_by() { return field<int32_t>(0x110); }        // gangsters, -1 = none
    List& orders() { return field<List>(0x114); }               // ids of guests
    List& seen() { return field<List>(0x130); }                 // pizzerias passed since the search began
    int32_t& visits(int company) { return field<int32_t>(0x14c + size_t(company) * 4); }
    int32_t& id() { return field<int32_t>(0x164); }
    Ptr<Building>& listed_in() { return field<Ptr<Building>>(0x168); }

    // --- Beginning and end: person_creation.cpp
    void create(Role, int32_t city, int32_t look, Restaurant* in, Profession of_applicant); // Any: no applicant
    void create(Reader&);
    void destroy();
    void create_figure(bool in_restaurant, Role shown_as, Profession of_applicant);
    void start_countdown(Countdown);
    Building* whereabouts() { return (inside() ? pizzeria() : building()).get(); }

    void save(Writer&);                                         // person_files.cpp
    void load(Reader&);                                         // the lists exist and are empty

    bool is(Role r) { return role() == r; }
    bool is(State s) { return state() == s; }
    bool is_guest() { return role() >= Role::Kid && role() <= Role::Tourist; }
    bool is_special_guest() { return is(Role::FatMan) || is(Role::Celebrity) || is(Role::CelebrityGuest); }
    bool is_vermin() { return is(Role::Rat) || is(Role::Cockroach) || is(Role::Woodworm); }
    bool is_fighter() { return is(Role::Policeman) || is(Role::Guard) || is(Role::Gangster) || is(Role::Thug); }
    bool is_dead() { return is(State::Dying) || is(State::Gone); }
    bool is_man() { return !look(); }
    bool fears_gangsters();

    void set_state(State);                                      // Gone and DeadVermin also remove the figure
    void set_job(Job);
    void set_bubble(Bubble);
    void show_bubble_picture(int picture);
    void clear_bubble_picture();
    void show_health();                                         // as a bar in place of the bubble
    void show_strength();                                       // of an employee off duty, with his profession
    void set_gait(int32_t gait);
    int32_t gait();
    bool remove_figure();
    void place_at(Node*);
    void place_at(Point);                                       // on the map
    Point position();                                           // of the picture; add kFeet or the map's origin
    Point map_position();
    void show_on_screen();                                      // moves the view to him
    Node* node() { return figure() ? figure()->node().get() : nullptr; }
    Cell* cell();                                               // on which he stands
    void redraw();                                              // the area he covered

    void pause_for(int seconds);
    void end_pause() { pause() = -1; }
    bool pause_over() { return --pause() == 0; }

    // Motions: sequences of the figure's animation, eight directions each.
    static constexpr int32_t kNoMotion = -1;
    int32_t motion() { return figure() ? figure()->sequence() : kNoMotion; }
    void start_motion(int32_t motion);
    void start_last_part(int32_t motion);                       // plays only its second segment
    void stop_motion();
    void set_speed(double skill);                               // percent
    void double_speed();
    void halve_speed();
    bool is_moving();                                           // plays a motion or walks
    bool is_walking();
    int direction_to(Point map_position);                       // 0..7
    int direction_to(Person&);
    bool is_near(Person&, int distance);

    // Movement
    bool move(Node* from, Node* to);
    bool turn_to(Node*);                                        // changes the way while walking
    void stop_walking();                                        // at the next node
    bool walk_to(Node*);
    bool start_work_at(Node*);                                  // walks there, or leaves when there is no way
    void halt();                                                // walking or standing motion, whatever runs
    void halt_and_leave();
    void walk_to_aim();
    void find_back();                                   // if he is lost: see Map::is_lost()
    void walk_about();
    void stroll();
    Node* way_out_of_queue();
    Node* walk_end();
    void restart_animation();
    void avoid_obstacles();                                     // after something was built
    bool loses_way(List& tiles);                                // if something is built on them
    bool loses_exit(List& tiles);

    // Buildings
    void go_to(Building&, Errand);
    void settle_in(Building&);                                  // home and plan become this one
    void move_home(int building_type, Building*);               // nullptr = any of the type
    // A town may have no building of the kind in which somebody lives. Then he has no home, and the original crashes as soon as he wants to go
    // there. He gets a residence at that moment.
    Building& need_home();
    void follow_plan();
    bool check_plan(int zone);                                  // true: somewhere else to go
    void hide_in(Building*);
    void come_out_of(Building*);
    void appear_at(Building&, bool list_him);
    void wait_or_leave();
    void look_for_pizzeria();
    int planned_stays(Building&);
    void make_plan(int kind = -1);                              // -1 = as the role has it
    void change_map(bool into_restaurant, Map*);
    void take_next_role();
    void enter_restaurant();
    void leave_restaurant();
    void turn_back(bool from_restaurant);                       // the building is closed or gone
    void give_up_job();
    bool leave_if_told();                                       // true: he leaves
    void end_shift(Restaurant*, bool over = true);
    bool return_stock(Restaurant&);

    // Gangsters and the police
    Weapon weapon();                                            // of a policeman
    void take_weapon();
};
constexpr bool operator<(Role a, Role b) { return int32_t(a) < int32_t(b); }
} // namespace pc2::sim
