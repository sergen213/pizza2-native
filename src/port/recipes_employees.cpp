// Employees, applicants and the names of people.
#include "port/guest_io.h"
#include "port/recipes.h"
#include "sim/archives.h"
#include "sim/city.h"
#include "sim/employee.h"
#include "sim/host.h"
#include "sim/names.h"
#include "sim/text_numbers.h"

namespace pc2::port {
using namespace guest;
namespace {
void create_names(Call& c) {
    const auto error = ref<sim::NameTable>(c.r.ecx).create(ref<sim::Archives>(c.args[0]), ptr<char>(c.args[1]));
    if (c.args[2]) ref<sim::NameTable::Error>(c.args[2]) = error;
    c.r.eax = c.r.ecx;
}
sim::Employee& employee(const Call& c) { return ref<sim::Employee>(c.r.ecx); }
void load_employee(Call& c) { FileReader r(c.args[0]); employee(c).load(r); }
void save_employee(Call& c) { FileWriter w(c.args[0]); employee(c).save(w); }
void create_loaded(Call& c) { employee(c).vtable() = sim::host().vtable(sim::Class::Employee); load_employee(c); c.r.eax = c.r.ecx; }
void create_employee(Call& c) { employee(c).create(int32_t(c.args[0]), sim::Profession(c.args[1])); c.r.eax = c.r.ecx; }
sim::NameTable& names(const Call& c) { return ref<sim::NameTable>(c.r.ecx); }

constexpr Replacement kFunctions[] = {
    {0x402cf0, "load names",            {0x81, 0xec, 0x04, 0x01, 0x00}, create_names, 12, true},
    {0x402fe0, "destroy names",         {0x56, 0x8b, 0xf1, 0x8b, 0x46}, [](Call& c) { names(c).destroy(); }, 0, true},
    {0x403020, "full name", {0x8b, 0x44, 0x24, 0x04, 0x53}, [](Call& c) {
        names(c).full_name(int32_t(c.args[0]), ptr<char>(c.args[1]), sim::texts()[sim::text_id::kSpace]);
    }, 8, true},
    {0x4030f0, "title and first name", {0x8b, 0x44, 0x24, 0x04, 0x56}, [](Call& c) {
        names(c).with_first_name(int32_t(c.args[0]), ptr<char>(c.args[1]), ptr<char>(c.args[2]));
    }, 12, true},
    {0x403150, "title and family name", {0x56, 0x8b, 0xf1, 0x0f, 0xbf}, [](Call& c) {
        names(c).with_family_name(ptr<char>(c.args[0]), ptr<char>(c.args[1]));
    }, 8, true},
    {0x4d36f0, "create saved employee", {0x8b, 0x44, 0x24, 0x04, 0x56}, create_loaded, 4, true},
    {0x4d3730, "create employee",       {0x64, 0xa1, 0x00, 0x00, 0x00}, create_employee, 8, true},
    native<&sim::Employee::person>(0x4d3910, "person of employee", {0x8b, 0x89, 0x14, 0x08, 0x00}, false),
    {0x4d3930, "name of employee", {0xe8, 0xdb, 0xff, 0xff, 0xff}, [](Call& c) { c.r.eax = to_guest(employee(c).person()->name()); }, 0, false},
    native<&sim::Employee::history_or_sum>(0x4d3940, "history of employee", {0x8b, 0x54, 0x24, 0x08, 0x33}, false),
    native<&sim::Employee::usual_wage>    (0x4d3990, "usual wage",          {0x83, 0xec, 0x08, 0x56, 0x8b}),
    {0x4d3a50, "load employee", {0x56, 0x8b, 0xf1, 0x57, 0x8b}, load_employee, 4, true},
    {0x4d3ba0, "save employee", {0x56, 0x8b, 0xf1, 0x57, 0x8b}, save_employee, 4, true},
    native<&sim::Employee::leave_restaurant>   (0x4d3cf0, "leave restaurant",    {0x53, 0x55, 0x56, 0x57, 0x8b}),
    native<&sim::Employee::leave_labour_market>(0x4d3e30, "leave labour market", {0x53, 0x56, 0x8b, 0xf1, 0x57}),
    native<&sim::Employee::set_portrait>       (0x4d3ef0, "set portrait",        {0x8b, 0x44, 0x24, 0x04, 0x89}),
    native<&sim::Employee::skill>              (0x4d3f90, "skill",               {0x8b, 0x51, 0x04, 0x8b, 0x49}, false),
    native<&sim::Employee::speed>              (0x4d3fc0, "speed",               {0x8b, 0x51, 0x38, 0x8b, 0x41}, false),
    native<&sim::Employee::health>             (0x4d3fe0, "health",              {0x8b, 0x41, 0x10, 0x8b, 0x49}, false),
    native<&sim::Employee::ability>            (0x4d4000, "ability",             {0x51, 0x53, 0x55, 0x56, 0x57}),
    native<&sim::Employee::set_duty>           (0x4d4070, "set duty",            {0x8a, 0x44, 0x24, 0x04, 0x56}),
    native<&sim::Employee::price_to_entice>    (0x4d40d0, "price to entice",     {0x8b, 0x51, 0x0c, 0xb8, 0x67}, false),
    native<&sim::Employee::values_changed>     (0x4d40f0, "values changed",      {0x8b, 0x81, 0x20, 0x08, 0x00}, false),
    native<&sim::Employee::set_motivation>     (0x4d4120, "set motivation",      {0x8b, 0x44, 0x24, 0x04, 0x89}, false),
    native<&sim::Employee::set_base_skill>     (0x4d4130, "set skill",           {0x8b, 0x44, 0x24, 0x04, 0x89}, false),
    native<&sim::Employee::set_base_speed>     (0x4d4140, "set speed",           {0x8b, 0x44, 0x24, 0x04, 0x89}, false),
    native<&sim::Employee::set_base_health>    (0x4d4150, "set health",          {0x8b, 0x44, 0x24, 0x04, 0x89}, false),
    native<&sim::Employee::set_wage>           (0x4d4160, "set wage",            {0x8b, 0x44, 0x24, 0x04, 0x89}, false),
    native<&sim::Employee::pass_hour>          (0x4d4170, "hour of employee",    {0x56, 0x8b, 0xf1, 0x57, 0x8b}),
    native<&sim::Employee::in_training>        (0x4d42c0, "in training",         {0x8b, 0x41, 0x14, 0x85, 0xc0}, false),
    native<&sim::Employee::in_treatment>       (0x4d42e0, "in treatment",        {0x8b, 0x41, 0x20, 0x85, 0xc0}, false),
    native<&sim::Employee::is_stable>          (0x4d42f0, "is stable",           {0x8b, 0x41, 0x14, 0x85, 0xc0}, false),
    native<&sim::Employee::is_getting_worse>   (0x4d4310, "is getting worse",    {0x8b, 0x41, 0x14, 0x85, 0xc0}, false),
    native<&sim::Employee::price_of>           (0x4d4330, "price of measure",    {0x8b, 0x44, 0x24, 0x04, 0x83}),
    native<&sim::Employee::apply>              (0x4d43a0, "apply measure",       {0x8b, 0x44, 0x24, 0x04, 0x56}),
    native<&sim::Employee::record_quarter>     (0x4d4480, "record quarter",      {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    native<&sim::City::add_new_applicant>      (0x4d4940, "new applicant",       {0x64, 0xa1, 0x00, 0x00, 0x00}),
    native<&sim::City::find_applicant>         (0x4d6a90, "find applicant",      {0x53, 0x55, 0x8b, 0xe9, 0x56}),
    {0x4d6ad0, "applicant", {0x8b, 0x44, 0x24, 0x04, 0x6a}, [](Call& c) {
        c.r.eax = to_guest(ref<sim::City>(c.r.ecx).applicants().at<sim::Applicant>(int32_t(c.args[0])));
    }, 4, false},
    native<&sim::City::applicants_for>  (0x4d6af0, "applicants for profession", {0x6a, 0xff, 0x68, 0x7b, 0x90}),
    native<&sim::City::count_applicants>(0x4d6ba0, "count applicants",          {0x51, 0x55, 0x8b, 0xa9, 0xdc}),
    {0x4d6c00, "remove applicant", {0x8b, 0x44, 0x24, 0x04, 0x8b}, [](Call& c) {
        c.r.eax = ref<sim::City>(c.r.ecx).remove_applicant(ref<sim::Applicant>(c.args[0]).employee.get());
    }, 4, true},
    native<&sim::City::remove_applicant>(0x4d6c10, "remove applicant of employee", {0x83, 0xec, 0x08, 0x53, 0x8b}),
};
} // namespace
std::span<const Replacement> employee_functions() { return kFunctions; }
} // namespace pc2::port
