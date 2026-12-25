#pragma once
#include "sim/list.h"
#include "sim/object.h"
#include "sim/stream.h"

namespace pc2::sim {
struct Company;
enum class Role : int32_t;

// What a mission asks for: twelve things each from the underworld, about business and about quality. Three of every four go together
// with one level, 0..3.
enum class Mission : int32_t {
    None = -1,
    BuildPoliceStation, ExtendHeadquarters, BuildHeadquarters,
    SendWoodworm, SendPunk, SendCockroach,
    AttackWarehouse, PoisonCelebrity, WinShooting,
    BombRestaurant, AbductCook, AttackHeadquarters,
    ExtendRestaurant, ExtendWarehouse, BuildWarehouse,
    Advertise, LargestRestaurant, BuildRestaurant,
    CelebrityComes, WinContest, EarnMoney,
    ManyGuestsAtOnce, EveryGuest, EarnMoreMoney,
    GoodRecipe, Deliveries, GoodAdvertising,
    GoodRoom, GoodMenu, HappyGuests,
    GoodStaff, AdvertiseEverywhere, NothingBad,
    GoodRestaurant, TakeGuestsAway, LoseNoGuests,
};
constexpr int kMissions = 36;

// Numbers of what a mission can bring, and of what happens when it fails. Most are counters in Missions; see mission_rewards.cpp.
// A number in a name: the user reads the same text as for the one without it.
enum class Reward : int32_t {
    None = -1,
    Courier = 1, Thug, Gangster, HalfPriceAttacks, HalfPriceAnnoyance, ThugTraining, GangsterTraining, StrongerGangsters,
    Money10000, Money50000, Money100000, CelebrityGuest,
    FreeWarehouse, FreeRestaurant, LargerInfluence, FastOvens,
    BetterWaiters, BetterCooks, FreeFurnishing, LowerWages,
    FreeCourses, FreeHealthResorts, BetterRooms, BetterRecipes,
    FreeAdvertising, OfficialFavour, PoliceFavour, MayorFavour,
    HalfRent, MoreResidents, ExtraStar, NewMayor,
    NoRent, FavouriteIngredients, CheapSupplier, Popularity,
    CheapExtension, CheapRestaurant, NewTrend, MoreGuests,
    FreeRats, FreeThugAttacks, FreeGangsterAttacks, FreeHandFromPolice,
    FreeStinkBombs, FreeCockroaches, Motivation, FreeAttacks,
    CheapHeadquarters, FreeHeadquartersExtension, FreeHeadquartersExtension2, FreeBomb,
    FreeHeadquarters, CheapHeadquartersExtension, HealthierGuards, StrongerGuards,
};
enum class Punishment : int32_t {
    None = -1,
    DearCourier = 1, DearThug, DearGangster, DearAttacks, DearGuardTraining, DearThugTraining, DearGangsterTraining, WeakerGangsters,
    Money5000, Money25000, Money50000, Money100000,
    DearWarehouse, DearRestaurant, SlowOvens, SmallInfluence,
    WorseWaiters, WorseCooks, DearFurnishing, HigherWages,
    DearCourses, DearHealthResorts, WorseRooms, WorseRecipes,
    DearAdvertising, OfficialDisfavour, PoliceDisfavour, MayorDisfavour,
    DearRent, FewerResidents, FewerStars, MayorDisfavour2,
    DearRent2, MissedTrend, DearSupplier, Unpopularity,
    DearExtension, DearRestaurant2, MissedTrend2, FewerGuests,
    DearRats, DearThugAttacks, DearGangsterAttacks, NoPoliceFavour,
    DearStinkBombs, DearCockroaches, LessMotivation, DearEverything,
    DearHeadquarters, DearHeadquartersExtension, DearHeadquartersExtension2, DearBomb,
    DearHeadquarters2, DearHeadquartersExtension3, SicklierGuards, WeakerGuards,
};

// The missions that are offered to the user in letters, one at a time, and what they left behind.
struct Missions : Object {
    static constexpr uint32_t kBytes = 0x250;
    static constexpr int kGivers = 13, kEffects = 57;
    enum class Kind : int32_t { None = -1, Underworld, Business, Quality, UnderworldOrBusiness, BusinessOrQuality, QualityOrUnderworld, Any };

    uint8_t& offered() { return field<uint8_t>(0x04); }                         // a letter is there
    Mission& noted() { return field<Mission>(0x08); }                           // see note()
    int32_t* had_giver() { return &field<int32_t>(0x0c); }                      // [kGivers]; nobody comes again before all others came
    Kind& kind() { return field<Kind>(0x40); }
    int32_t& level() { return field<int32_t>(0x44); }                           // 0..3
    Mission& mission() { return field<Mission>(0x48); }
    int32_t& hours_left() { return field<int32_t>(0x4c); }
    Reward& reward() { return field<Reward>(0x50); }
    Punishment& punishment() { return field<Punishment>(0x54); }
    int32_t& giver() { return field<int32_t>(0x58); }
    int32_t& hours_to_offer() { return field<int32_t>(0x5c); }                  // the next one
    uint8_t& accepted() { return field<uint8_t>(0x60); }
    int32_t& letter() { return field<int32_t>(0x64); }                          // position among the messages, or id
    List& counted() { return field<List>(0x68); }                               // guests, deliveries and so on; or the building where it has to happen
    int32_t& amount() { return field<int32_t>(0x84); }                          // that is asked for
    int32_t* rewards() { return &field<int32_t>(0x88); }                        // [kEffects], by Reward. Most are counters: how often it may still happen, or how strong it is
    int32_t& half_price_annoyances() { return field<int32_t>(0x9c); }
    int32_t& free_thug_training() { return field<int32_t>(0xa0); }
    int32_t& free_gangster_training() { return field<int32_t>(0xa4); }
    int32_t& stronger_gangsters() { return field<int32_t>(0xa8); }
    int32_t& expected_visitors() { return field<int32_t>(0xb8); }               // celebrities
    int32_t& free_warehouse() { return field<int32_t>(0xbc); }                  // the next one
    int32_t& free_restaurant() { return field<int32_t>(0xc0); }
    int32_t& larger_influence() { return field<int32_t>(0xc4); }
    int32_t& fast_ovens() { return field<int32_t>(0xc8); }                      // the smallest so many of the eight sizes
    int32_t& free_furnishing() { return field<int32_t>(0xd4); }                 // by the computer, the next one
    int32_t& free_courses() { return field<int32_t>(0xdc); }                    // for staff, so are the treatments
    int32_t& free_treatments() { return field<int32_t>(0xe0); }
    int32_t& better_layout() { return field<int32_t>(0xe4); }
    int32_t& better_recipes() { return field<int32_t>(0xe8); }
    int32_t& free_advertising() { return field<int32_t>(0xec); }
    int32_t& mayor_gifts() { return field<int32_t>(0xf8); }                     // while there are any the mayor prefers the player to every sponsor
    int32_t& half_rent() { return field<int32_t>(0xfc); }
    int32_t& no_rent() { return field<int32_t>(0x10c); }
    int32_t& cheap_supplier() { return field<int32_t>(0x114); }                 // see supplier_of()
    int32_t& cheap_extension() { return field<int32_t>(0x11c); }
    int32_t& cheap_headquarters_extension() { return field<int32_t>(0x160); }
    int32_t& cheap_restaurant() { return field<int32_t>(0x120); }
    int32_t& free_rats() { return field<int32_t>(0x12c); }
    int32_t& free_stink_bombs() { return field<int32_t>(0x13c); }
    int32_t& free_cockroaches() { return field<int32_t>(0x140); }
    int32_t& free_attacks() { return field<int32_t>(0x148); }
    int32_t& cheap_headquarters() { return field<int32_t>(0x14c); }
    int32_t& free_headquarters_extension() { return field<int32_t>(0x150); }
    int32_t& free_headquarters() { return field<int32_t>(0x15c); }
    int32_t& healthier_guards() { return field<int32_t>(0x164); }
    int32_t& stronger_guards() { return field<int32_t>(0x168); }
    int32_t* punishments() { return &field<int32_t>(0x16c); }                   // [kEffects], by Punishment
    int32_t& dear_guard_training() { return field<int32_t>(0x180); }
    int32_t& dear_thug_training() { return field<int32_t>(0x184); }
    int32_t& dear_gangster_training() { return field<int32_t>(0x188); }
    int32_t& weaker_gangsters() { return field<int32_t>(0x18c); }
    int32_t& dear_warehouse() { return field<int32_t>(0x1a0); }
    int32_t& dear_restaurant() { return field<int32_t>(0x1a4); }
    int32_t& slow_ovens() { return field<int32_t>(0x1a8); }                     // like fast_ovens()
    int32_t& small_influence() { return field<int32_t>(0x1ac); }
    int32_t& dear_furnishing() { return field<int32_t>(0x1b8); }
    int32_t& dear_courses() { return field<int32_t>(0x1c0); }
    int32_t& dear_treatments() { return field<int32_t>(0x1c4); }
    int32_t& worse_layout() { return field<int32_t>(0x1c8); }
    int32_t& worse_recipes() { return field<int32_t>(0x1cc); }
    int32_t& dear_advertising() { return field<int32_t>(0x1d0); }
    int32_t& dear_rent() { return field<int32_t>(0x1e0); }
    int32_t& dear_supplier() { return field<int32_t>(0x1f8); }
    int32_t& dear_rats() { return field<int32_t>(0x210); }
    int32_t& dear_stink_bombs() { return field<int32_t>(0x220); }
    int32_t& dear_cockroaches() { return field<int32_t>(0x224); }
    int32_t& dear_everything() { return field<int32_t>(0x22c); }
    int32_t& dear_extension() { return field<int32_t>(0x200); }
    int32_t& dear_headquarters_extension() { return field<int32_t>(0x234); }
    int32_t& dear_headquarters() { return field<int32_t>(0x230); }
    int32_t& sicklier_guards() { return field<int32_t>(0x248); }
    int32_t& weaker_guards() { return field<int32_t>(0x24c); }

    static constexpr int32_t supplier_of(int32_t code) { return code / 100'000 - 1; }     // -1: none
    static constexpr int32_t supplier_code(int32_t supplier) { return (supplier + 1) * 100'000; }

    void create();
    void create(Reader&);
    void destroy();
    void load(Reader&);
    void save(Writer&);

    // ---- offers: missions.cpp
    static constexpr int32_t kChoose = -1;
    void offer(int32_t giver, int32_t level, Mission, int32_t hours, int32_t amount, Reward, Punishment);   // kChoose or None: left to the game
    static int32_t level_for(int32_t giver);
    // How a giver judges the user, 0..3: these thirteen by number of the giver.
    static int32_t underworld_talent();
    static int32_t underworld_staff();
    static int32_t wealth();
    static int32_t score_share();
    static int32_t best_restaurant();
    static int32_t best_staff();
    static int32_t bad_reputation();
    static int32_t public_talent();
    static int32_t business_talent();
    static int32_t income_share();
    static int32_t crime_share();
    static int32_t medals_won();
    static int32_t headquarters();

    Mission choose_mission();                       // of the kind and level; sets hours_left() and amount() as well
    Mission choose_from_underworld();
    Mission choose_about_business();
    Mission choose_about_quality();
    Reward choose_reward(Kind);
    Punishment choose_punishment(Kind);

    // ---- progress: missions.cpp
    void note(Mission, int32_t item = -1);               // something the mission asks for begins or has happened; item -1: nothing to be counted
    // Success, if that was all. value: an amount of money, or an item that must have been noted; -1: none. A mission of None fits every one;
    // at_once other than -1 is success without any question.
    void check(Mission, int32_t value = -1, int32_t at_once = -1);
    void count_income(int32_t amount);              // for the missions to earn money
    void check_limit(Mission, int32_t most);        // failure when more has been counted
    void work_hour(int32_t hour);
    bool everybody_came();                          // true for all other missions
    void forget();                                  // the mission, not its effects

    // For some group of guests, in one of the user's restaurants or for one of his recipes
    static bool has_recipe_above(int32_t percent);
    static bool has_room_above(int32_t percent);
    static bool has_menu_above(int32_t percent);
    static bool has_staff_above(int32_t percent);
    static bool no_rating_below(int32_t percent);   // for all groups and in all restaurants

    // ---- effects: mission_rewards.cpp
    void give_reward();
    void punish();
    void count_down(int32_t effect, bool of_rewards);
private:
    Mission take(Mission first_of_kind, int32_t choice);
    void succeed();
    void fail();
};

// Functions of the original that missions use, until they are native.
class MissionPorts {
public:
    // The city
    static constexpr int32_t kEverybody = -1;
    virtual void change_opinion(int32_t company, int32_t percent, int32_t group) = 0;
    virtual void move_guests(int32_t count, int32_t company, bool come) = 0;    // or go: from the group that visits the company most
    // What the user sees
    virtual void remove_letter(int32_t id) = 0;
    virtual void close_letter() = 0;                                            // if a mission is on the screen
    virtual void tell_success(Reward) = 0;
    virtual void tell_failure(Punishment) = 0;
    enum class News { Success, Failure, Stars };
    virtual void refresh(News) = 0;
protected:
    ~MissionPorts() = default;
};
void set_mission_ports(MissionPorts&);
MissionPorts& mission_ports();
} // namespace pc2::sim
