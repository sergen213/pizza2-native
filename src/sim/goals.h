#pragma once
#include "sim/object.h"

namespace pc2::sim {
struct Company;
class Reader;
class Writer;

// What the player has to reach in a mission or a free game, up to three things at a time, and how far he is.
struct Goals : Object {
    static constexpr uint32_t kBytes = 0xd8;
    static constexpr int kActive = 3, kKinds = 44;
    static constexpr int32_t kUnused = -1;
    // Shares are percent of the visits that all companies had. Those of a day are only looked at when it is over.
    enum Kind : int32_t {
        kHeadquarters = 0,                          // of level 3, in a free game of level 6
        kEvent1 = 1,                                // something has to happen once; so it is with the other events
        kOwnRestaurant = 2,                         // built, not leased
        kBigShots60 = 3, kLargerRestaurant = 4,
        kOwnIngredients = 5,                        // a warehouse for every restaurant
        kEvent6 = 6,                                // ten times without a break
        kEvent7 = 7,
        kStar = 8, kFourStars = 9,
        kUnpopularRival = 10,                       // a tenth of the guests does not like one of them
        kVisits50 = 11,
        kBestPizza = 12,                            // sold twice as often as any pizza of the others
        kPoliceStations = 13,
        kStayUntilTheEnd = 14,
        kFurnishedRoom = 15,
        kHalfOfAllPizzas = 16,
        kMoney250000 = 17,
        kEvent18 = 18, kEvent19 = 19, kEvent20 = 20, // the second one twice
        kFiveInProfit = 21, kBestWorkers = 22, kSales50 = 23, kLoutsAndBigShots70 = 24, kEvent25 = 25,
        kProtectionMoney = 26, kFiveLargest = 27,
        kStayInBusiness = 28,
        kEvent29 = 29,                              // twice
        kMoney100000 = 30, kMoney500000 = 31, kMoney1000000 = 32, kMoney2000000 = 33,
        kSales70 = 34, kSales80 = 35, kVisits80 = 36,
        kKids60 = 37, kTeens60 = 38, kStudents60 = 39, kLouts60 = 40, kYuppies60 = 41, kGothics60 = 42, kTourists60 = 43,
    };

    int32_t& kind(int i) { return field<int32_t>(size_t(0x04 + i * 4)); }
    int32_t& progress(int of_kind) { return field<int32_t>(size_t(0x10 + of_kind * 4)); }
    int32_t& hours_left() { return field<int32_t>(0xc0); }
    uint8_t& achieved(int i) { return field<uint8_t>(size_t(0xc4 + i)); }
    int32_t& special() { return field<int32_t>(0xc8); }         // the city's rule
    uint8_t& is_won() { return field<uint8_t>(0xcc); }
    int32_t& is_over() { return field<int32_t>(0xd0); }         // 0 only in the city whose rule is 1
    static constexpr int32_t kTutorialEnd = 10;
    int32_t& tutorial_step() { return field<int32_t>(0xd4); }   // begins at 0 in that city; kTutorialEnd or more: over, or never begun

    void create();                                              // from the city's file, or from what the player chose
    void create(Reader&);
    void load(Reader&);
    void save(Writer&);
    bool is_wanted(int32_t of_kind);
    void set_progress(int32_t of_kind, int32_t value);          // these two do nothing for other goals
    void add_progress(int32_t of_kind);
    void break_series() { progress(kEvent6) = 0; }
    void pass_hour(int32_t hour);
    void check(int32_t hour, bool give_all);
private:
    bool is_reached(int32_t of_kind, Company& own, bool day_is_over, int32_t& count);
};
Goals& users_goals();
void lose_campaign();                                           // leaves the running game

class GoalPorts {
public:
    // Of companies
    virtual int32_t headquarters_level(Company&) = 0;
    virtual int32_t built_restaurants(Company&) = 0;
    virtual int32_t most_sold(Company&, int32_t day) = 0;       // of one pizza
    virtual int32_t all_sold(Company&, int32_t day) = 0;
    virtual int32_t average_worker(Company&) = 0;
    virtual int32_t share_of_visits(int32_t group, int32_t company) = 0; // kAll: all groups
    virtual int32_t share_of_sales(int32_t company) = 0;
    // For the player
    virtual void announce_victory() = 0;
    enum class Screen : int32_t { MissionLost = 3, GameLost = 5 };
    virtual void leave_game(Screen) = 0;
protected:
    ~GoalPorts() = default;
};
void set_goal_ports(GoalPorts&);
} // namespace pc2::sim
