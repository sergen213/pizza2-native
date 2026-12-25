#pragma once
#include "sim/list.h"
#include "sim/person.h"
#include "sim/stream.h"

namespace pc2::sim {
struct City;
struct NameTable;
struct Player;
struct Restaurant;
struct Shift;
enum class Profession : uint8_t { Cook, Manager, Waiter, ErrandBoy, Count, Any = 0xff };
enum class Duty : uint8_t { AnswerPhone = 1, FetchStock = 2 };          // of an errand boy

// The personal file of somebody who is or wants to be employed; his figure is a Person.
struct Employee : Object {
    static constexpr uint32_t kBytes = 0x828;
    static constexpr int32_t kNobody = -1, kQuarters = 100;
    enum Value : int32_t { Skill, Speed, Motivation, Health };          // that change slowly
    enum History : int32_t { Ability, SkillThen, SpeedThen, MotivationThen, HealthThen, kHistories };
    // What an employer can do for him, by name of the button: a course, money, a stay at a health resort, another course.
    enum class Measure : int32_t { TrainSkill, Bonus, Treatment, TrainSpeed };

    int32_t& base_skill() { return field<int32_t>(0x04); }              // all in percent; without the effect of age
    int32_t& base_speed() { return field<int32_t>(0x08); }
    int32_t& motivation() { return field<int32_t>(0x0c); }
    int32_t& base_health() { return field<int32_t>(0x10); }
    int32_t& pending(Value v) { return field<int32_t>(0x14 + size_t(v) * 4); } // still to come, one point per hour
    int32_t& look() { return field<int32_t>(0x24); }
    static constexpr int kPortraitParts = 4;                            // show motivation, skill, speed and health
    int32_t& portrait(int part) { return field<int32_t>(0x28 + size_t(part) * 4); } // number of the picture
    int32_t& age() { return field<int32_t>(0x38); }
    int32_t& wage() { return field<int32_t>(0x3c); }
    int32_t& field_40() { return field<int32_t>(0x40); }
    int32_t& history(History h, int32_t quarter) { return field<int32_t>(0x44 + size_t(h * kQuarters + quarter) * 4); }
    int32_t& person_id() { return field<int32_t>(0x814); }
    int32_t& city() { return field<int32_t>(0x818); }
    int32_t& company() { return field<int32_t>(0x81c); }                // kNobody: unemployed
    int32_t& restaurant() { return field<int32_t>(0x820); }
    Profession& profession() { return field<Profession>(0x824); }
    Duty& duty() { return field<Duty>(0x825); }

    void create(int32_t city, Profession);                              // city -1: only the file, nobody in the city
    void save(Writer&);
    void load(Reader&);
    Person* person();
    int32_t history_or_sum(int32_t history, int32_t quarter);           // quarter -1: sum
    void record_quarter();

    int32_t skill();
    int32_t speed();
    int32_t health();
    int32_t ability();                                                  // 0..100, all together
    int32_t usual_wage(Player*);                                        // for a company led by this player
    void set_motivation(int32_t);
    void set_base_skill(int32_t);
    void set_base_speed(int32_t);
    void set_base_health(int32_t);
    void set_wage(int32_t);
    void set_duty(Duty);

    void pass_hour();
    bool in_training() { return pending(Skill) > 0 || pending(Speed) > 0; }
    bool in_treatment() { return pending(Health) > 0; }
    bool is_getting_worse() { return pending(Skill) < 0 || pending(Speed) < 0 || pending(Motivation) < 0; }
    bool is_stable() { return !pending(Skill) && !pending(Speed) && !pending(Motivation); }
    int32_t price_of(Measure);
    void apply(Measure);
    int32_t price_to_entice() { return motivation() / 10 * wage() * 10; } // away from his employer

    void leave_restaurant();                                            // with a last wage; looks for work again
    void leave_labour_market();                                         // for ever
    void set_portrait(int32_t look);
    void values_changed();                                              // tells the restaurant
};

class EmployeePorts {
public:
    virtual void create_person(Person&, Role, int32_t city, int32_t sex, Restaurant*, Profession) = 0;
    virtual int32_t add_person(Person&) = 0;                            // returns the id
    virtual const NameTable& names() = 0;
    virtual const char* space() = 0;                                    // between first name and family name
    virtual int32_t portrait_pictures(int part) = 0;                    // how many there are
    virtual void set_bubble(Person&, Bubble) = 0;
    virtual void change_role(Person&) = 0;                              // to next_role()
    virtual void show_strength(Person&) = 0;
    virtual Restaurant* restaurant(int32_t company, int32_t id) = 0;
    virtual void staff_changed(Restaurant&) = 0;
    virtual void update_speeds(Restaurant&) = 0;
    virtual void pay_wage(Restaurant&, Profession, float amount) = 0;
    virtual Shift* shift_of(Restaurant&, Employee&) = 0;                // nullptr: works elsewhere
    virtual void dismiss(Restaurant&, Shift&) = 0;
    virtual void add_applicant(City&, Employee&) = 0;
    virtual bool is_free_game() = 0;
protected:
    ~EmployeePorts() = default;
};
void set_employee_ports(EmployeePorts&);
EmployeePorts& employee_ports();
Person& new_person(Role, int32_t city, int32_t sex = 0, Restaurant* = nullptr, Profession = Profession::Any); // has no name and is not in the game yet
} // namespace pc2::sim
