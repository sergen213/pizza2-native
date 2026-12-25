#pragma once
#include "sim/figure.h"
#include "sim/list.h"
#include "sim/object.h"

namespace pc2::sim {
struct Building;
struct Restaurant;
class Reader;
enum class Profession : uint8_t;
struct Node;
struct Map;
// What somebody is, named as in the game's texts. Only those that native code mentions.
enum class Role : int32_t {
    Kid = 0, Teen, Student, Lout, Yuppie, BigShot, Gothic, Tourist, LastGuest = Tourist, // the eight groups of guests
    Official = 0x0a, FatMan = 0x0b, Supplier = 0x0c, Policeman = 0x0d, Cleaner = 0x0e, Celebrity = 0x0f, JobSeeker = 0x10, Cook = 0x11, Manager = 0x12, Waiter = 0x13, ErrandBoy = 0x14, Punk = 0x16, Guard = 0x17, Mayor = 0x18,
    Vermin1 = 0x1a, Vermin2 = 0x1b, Vermin3 = 0x1c, Gangster = 0x1d, Thug = 0x1e, Courier = 0x1f, Exterminator = 0x20, CelebrityGuest = 0x21, FlyerBoy = 0x22, Resident = 0x23, Killer1 = 0x2b, Killer2 = 0x2c, Bomber = 0x2d, Explosion = 0x2e, Saboteur = 0x2f,
};
constexpr int kGuestGroups = 8;
enum class State : int32_t { AtBuilding = 4, Deciding = 5, Standing = 6, GoingToWork = 8, Eating = 0x0d, Baking = 0x0e, Arrived = 0x18, Complaining = 0x1a, Vanishing = 0x1f,
    Outside1 = 0x2d, Outside2 = 0x2e, Unloading = 0x34, Down1 = 0x38, Down2 = 0x39 };
// Why somebody visits a place.
enum class Job : int32_t {
    None = -1, Harass = 1, PlantBomb = 2, ReleaseRats = 3, FillStock = 4, BlowUpHeadquarters = 5, Fight = 6, ReleaseCockroaches = 7, ReleaseWoodworms = 9,
    PlantStinkBomb = 0x0d, Abduct = 0x0e, SmashFurniture = 0x0f, FrightenGuests = 0x10, PlantFireBomb = 0x11, Protect = 0x12, RaidGangsters = 0x16, RaidAll = 0x17,
    DeliverStock = 0x18, DemandProtectionMoney = 0x19, CollectProtectionMoney = 0x1a, RaidStockroom = 0x1b, BlowUpWarehouse = 0x1d,
};
// What sets the countdown. Its length depends on the role.
enum class Countdown : int32_t {
    UntilHungry = 0, Search = 1, GiveUp = 2, ForWaiter = 3, ForPizza = 4, ShowVerdict = 5, Eat = 6, ShowComplaint = 7, OnThePhone = 8, PizzaIsComing = 9,
};
enum class Errand : int32_t { Visit = 1, GoHome = 3, Stay = 5, AttackHeadquarters = 0x0c };
// Wishes, complaints and signs above the head.
enum class Bubble : int16_t {
    None = -1, FetchesStock = 0x10, OnThePhone = 0x11, Dismissed = 0x13, InTraining = 0x21, Exhausted = 0x24, OnLeave = 0x25, Unmotivated = 0x26, InTreatment = 0x27,
};

struct Person : Object {
    static constexpr uint32_t kBytes = 0x16c;
    char* name() { return &field<char>(0x04); }
    int32_t& look() { return field<int32_t>(0x24); }            // the lowest bit is the sex
    int32_t& city() { return field<int32_t>(0x28); }
    int32_t& expected_rating() { return field<int32_t>(0x2c); }
    Role& role() { return field<Role>(0x30); }
    int32_t& guest_group() { return field<int32_t>(0x34); }
    State& state() { return field<State>(0x38); }
    int32_t& time_zone() { return field<int32_t>(0x3c); }       // of the plan, -1 = none yet
    Bubble& bubble() { return field<Bubble>(0x40); }
    int32_t& countdown() { return field<int32_t>(0x44); }
    int32_t& countdown_start() { return field<int32_t>(0x48); }
    int32_t& searching() { return field<int32_t>(0x4c); }
    int32_t& employee() { return field<int32_t>(0x50); }        // id of the personal file
    int32_t& found() { return field<int32_t>(0x54); }
    int32_t& squad() { return field<int32_t>(0x58); }           // of a policeman
    int32_t& opinion(int32_t company) { return field<int32_t>(0x5c + size_t(company) * 4); } // -100..100
    int32_t& inside() { return field<int32_t>(0x74); }          // a restaurant
    Role& next_role() { return field<Role>(0x78); }
    int32_t& until_slot() { return field<int32_t>(0x7c); }      // staff: when the shift ends or the way home begins, or kNoSlot
    uint8_t& off_duty() { return field<uint8_t>(0x80); }
    uint8_t& sent_away() { return field<uint8_t>(0x81); }
    int32_t& facing() { return field<int32_t>(0x84); }          // guests: direction of the chair
    int32_t& goal() { return field<int32_t>(0x88); }            // a cell, or the id of a stock
    int32_t& target() { return field<int32_t>(0x8c); }          // piece of furniture, person or company; of guests the cell of their chair
    int32_t& errand() { return field<int32_t>(0x90); }
    int32_t& pause() { return field<int32_t>(0x94); }           // steps, -1 = none
    int32_t& counter() { return field<int32_t>(0x98); }
    int32_t& verdict() { return field<int32_t>(0x9c); }         // picture shown after the meal
    int32_t& weapon() { return field<int32_t>(0xa0); }
    int32_t& has_plan() { return field<int32_t>(0xa0); }        // guests: another place in every time zone
    Job& job() { return field<Job>(0xa4); }
    int32_t& health() { return field<int32_t>(0xa8); }          // percent
    int32_t& last_rating(int32_t company) { return field<int32_t>(0xac + size_t(company) * 4); } // of its restaurants, by a guest
    Ptr<Map>& map() { return field<Ptr<Map>>(0xc4); }
    Ptr<Figure>& figure() { return field<Ptr<Figure>>(0xc8); }
    Ptr<Building>& home() { return field<Ptr<Building>>(0xcc); }
    Ptr<Building>& aim() { return field<Ptr<Building>>(0xd0); }
    static constexpr int32_t kTimeZones = 8;                    // of three hours each
    Ptr<Building>& plan(int32_t zone) { return field<Ptr<Building>>(0xd4 + size_t(zone) * 4); }
    Ptr<Building>& pizzeria() { return field<Ptr<Building>>(0xf4); } // where he is or goes
    Ptr<Node>& destination() { return field<Ptr<Node>>(0xf8); }  // of the footpaths
    Ptr<Building>& building() { return field<Ptr<Building>>(0xfc); }
    Ptr<Building>& assignment() { return field<Ptr<Building>>(0x100); }
    uint8_t& waits_for_shift() { return field<uint8_t>(0x104); } // in a building
    int32_t& condition() { return field<int32_t>(0x108); }
    static constexpr int32_t kAtEvent = 10, kLeaving = 11, kAbductedOrHurt = 12;     // in the stadium; his work is done
    int32_t& partner() { return field<int32_t>(0x10c); }        // id of another person. Officials: the office. Policemen: their weapon. Guards: the restaurant they protect or -1
    int32_t& hired_by() { return field<int32_t>(0x110); }       // company of a gangster, thug, courier or guard, or -1
    List& orders() { return field<List>(0x114); }               // ids of guests
    List& seen() { return field<List>(0x130); }                 // pizzerias passed since the search began
    int32_t& visits(int32_t company) { return field<int32_t>(0x14c + size_t(company) * 4); }
    int32_t& id() { return field<int32_t>(0x164); }
    Ptr<Building>& listed_in() { return field<Ptr<Building>>(0x168); }

    // --- Beginning and end: person_creation.cpp
    void create(Role, int32_t city, int32_t look, Restaurant* in, Profession of_applicant); // Any: no applicant
    void create(Reader&);
    void destroy();
    void create_figure(bool in_restaurant, Role shown_as, Profession of_applicant);
    void start_countdown(Countdown);

    static constexpr int32_t kNoSlot = 0xff;
    bool is_guest() { return role() <= Role::LastGuest; }
    bool is_special_guest() { return role() == Role::FatMan || role() == Role::Celebrity || role() == Role::CelebrityGuest; }
    bool is_outside() { return state() == State::Outside1 || state() == State::Outside2; }
    bool is_vermin() { return role() >= Role::Vermin1 && role() <= Role::Vermin3; }
    bool is_man() { return !look(); }
    Building* whereabouts() { return (inside() ? pizzeria() : building()).get(); }
    Node* node() { return figure() ? figure()->node().get() : nullptr; }
};

// Functions of people that are not native yet.
class PersonCreationPorts {
public:
    virtual void set_bubble(Person&, Bubble) = 0;
    virtual void make_plan(Person&) = 0;
    virtual void place_at(Person&, Node*) = 0;
    virtual void set_gait(Person&, int32_t) = 0;
    virtual void load(Person&, Reader&) = 0;
    virtual void remove_figure(Person&) = 0;
protected:
    ~PersonCreationPorts() = default;
};
void set_person_creation_ports(PersonCreationPorts&);
} // namespace pc2::sim
