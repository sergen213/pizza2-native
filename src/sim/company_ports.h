#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>
#include "sim/ad_campaign.h"
#include "sim/person.h"
#include "sim/account.h"
#include "sim/stream.h"

namespace pc2::sim {
struct Building;
struct City;
struct Company;
struct FurnitureType;
struct List;
struct Recipe;
struct Restaurant;
struct Warehouse;

enum class Text { Blank, Overdrawn, OverdrawnWarning, OverdrawnLastWarning, Attack, Annoyances };
enum class Window { Main, Info };
enum class Notice { MoneyChanged, MenuChanged, SupplyChanged, CompanyChanged, OwnCompanyChanged };

// What companies need from parts of the game that are not native yet. A quarter, year or category may be kAll.
class CompanyPorts {
public:
    virtual void destroy(void* object) = 0;                             // of any class of the original; nullptr is allowed
    virtual int save_version() = 0;                                     // of the game that is being loaded
    virtual uint32_t start_year() = 0;

    // Advertising
    virtual void warn_of_bad_advertising() = 0;                                 // unless that message is open

    virtual void forget_recipe(Recipe*) = 0;                                    // in the pages that show it

    // Persons
    virtual void send_everybody_out(Building*) = 0;

    // Missions and the end of the game
    virtual void count_income_for_missions(int32_t amount) = 0;
    virtual void end_own_game() = 0;

    // Tables and files
    virtual void read_data_file(const char* name, const std::function<void(Reader&)>&) = 0;
    virtual const char* ingredient_name(int32_t number) = 0;                    // from 0
    virtual const char* furniture_name(int32_t record) = 0;
    virtual const std::byte* furniture_records() = 0;                           // see FurnitureType
    virtual Ptr<FurnitureType>* furniture_by_sprite() = 0;

    // Around the game
    virtual const char* text(Text) = 0;
    virtual const char* task_name(Job) = 0;                                    // nullptr: has none
    virtual void message(Text title, Text) = 0;
    virtual void notify(Window, Notice) = 0;                                    // nothing when the window is closed
    virtual void show_payment(double cash_before, float amount) = 0;            // the money counts down
    virtual void show_income(double cash_before, float amount) = 0;
protected:
    ~CompanyPorts() = default;
};
CompanyPorts& company_ports();
void set_company_ports(CompanyPorts&);
} // namespace pc2::sim
