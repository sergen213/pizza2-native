// Employees, applicants and the names of people.
#include "port/guest_io.h"
#include "port/recipes.h"
#include "sim/city.h"
#include "sim/employee.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/names.h"
#include "sim/restaurant.h"

namespace pc2::port {
using namespace guest;
namespace {
constexpr addr kNames = 0x57ba10, kSpace = 0x582e4c, kSettings = 0x57bb20, kPortraitPictures = 0x58557c, kArchives = 0x57c5d8;
constexpr uint32_t kShifts = 0x1500;            // list in a restaurant
constexpr uint32_t kAll = uint32_t(-1);
template <class T> uint32_t at(T& object) { return to_guest(&object); }
addr game_at() { return at(sim::game()); }

struct Ports final : sim::EmployeePorts {
    void create_person(sim::Person& p, sim::Role role, int32_t city, int32_t sex, sim::Restaurant* r, sim::Profession job) override {
        thiscall(0x504610, at(p), {uint32_t(role), uint32_t(city), uint32_t(sex), to_guest(r), job == sim::Profession::Any ? kAll : uint32_t(job)});
    }
    int32_t add_person(sim::Person& p) override { return int32_t(thiscall(0x482790, game_at(), {at(p)})); }
    const sim::NameTable& names() override { return ref<sim::NameTable>(ref<addr>(kNames)); }
    const char* space() override { return ptr<char>(ref<addr>(kSpace)); }
    int32_t portrait_pictures(int part) override { return ref<int32_t>(kPortraitPictures + uint32_t(part) * 4); }
    void set_bubble(sim::Person& p, sim::Bubble b) override { thiscall(0x507550, at(p), {uint32_t(b)}); }
    void change_role(sim::Person& p) override { thiscall(0x507a80, at(p)); }
    void show_strength(sim::Person& p) override { thiscall(0x50ac30, at(p)); }
    sim::Restaurant* restaurant(int32_t company, int32_t id) override { return ptr<sim::Restaurant>(thiscall(0x489820, game_at(), {uint32_t(company), uint32_t(id)})); }
    void staff_changed(sim::Restaurant& r) override { thiscall(0x4805d0, at(r)); }
    void update_speeds(sim::Restaurant& r) override { thiscall(0x480690, at(r)); }
    void pay_wage(sim::Restaurant& r, sim::Profession job, float amount) override {
        constexpr uint32_t kKinds[] = {6, 8, 7, 13};            // in the books
        thiscall(0x477e40, at(r), {kKinds[size_t(job)], bits(amount), 0, kAll});
    }
    sim::Shift* shift_of(sim::Restaurant& r, sim::Employee& e) override {
        const uint32_t position = thiscall(0x47c370, at(r), {at(e)});
        return position == kAll ? nullptr : r.field<sim::List>(kShifts).at<sim::Shift>(int32_t(position));
    }
    void dismiss(sim::Restaurant& r, sim::Shift& s) override { thiscall(0x47a9d0, at(r), {at(s), 0}); }
    void add_applicant(sim::City& c, sim::Employee& e) override { thiscall(0x4d8610, at(c), {at(e)}); }
    bool is_free_game() override { return ref<uint8_t>(kSettings) != 0; }
} g_ports;

class ArchiveLines final : public sim::TextLines {
public:
    explicit ArchiveLines(addr archives, uint32_t file) : archives_(archives), file_(file) {}
    bool next(char* line, uint32_t bytes) override {
        auto* const to = &scratch<char>();
        if (thiscall(0x402840, archives_, {to_guest(to), bytes, file_}) == uint32_t(-1)) return false;
        std::strcpy(line, to);
        return true;
    }
private:
    addr archives_;
    uint32_t file_;
};
void create_names(Call& c) {
    const addr archives = c.args[0], result = c.args[2];
    const uint32_t file = thiscall(0x402290, archives, {c.args[1], 0});
    ArchiveLines lines(archives, file);
    const auto error = ref<sim::NameTable>(c.r.ecx).create(file ? &lines : nullptr);
    if (file) thiscall(0x402990, archives, {file});
    if (result) ref<sim::NameTable::Error>(result) = error;
    c.r.eax = c.r.ecx;
}
sim::Employee& employee(const Call& c) { return ref<sim::Employee>(c.r.ecx); }
void load_employee(Call& c) { FileReader r(c.args[0]); employee(c).load(r); }
void save_employee(Call& c) { FileWriter w(c.args[0]); employee(c).save(w); }
void create_loaded(Call& c) { employee(c).vtable() = sim::host().vtable(sim::Class::Employee); load_employee(c); c.r.eax = c.r.ecx; }
void create_employee(Call& c) { employee(c).create(int32_t(c.args[0]), sim::Profession(c.args[1])); c.r.eax = c.r.ecx; }
sim::NameTable& names(const Call& c) { return ref<sim::NameTable>(c.r.ecx); }

constexpr Replacement kFunctions[] = {
    {0x402cf0, "load names", {0x81, 0xec, 0x04, 0x01, 0x00}, create_names, 12, true},
    {0x402fe0, "destroy names", {0x56, 0x8b, 0xf1, 0x8b, 0x46}, [](Call& c) { names(c).destroy(); }, 0, true},
    {0x403020, "full name", {0x8b, 0x44, 0x24, 0x04, 0x53}, [](Call& c) { names(c).full_name(int32_t(c.args[0]), ptr<char>(c.args[1]), g_ports.space()); }, 8, true},
    {0x4030f0, "title and first name", {0x8b, 0x44, 0x24, 0x04, 0x56}, [](Call& c) { names(c).with_first_name(int32_t(c.args[0]), ptr<char>(c.args[1]), ptr<char>(c.args[2])); }, 12, true},
    {0x403150, "title and family name", {0x56, 0x8b, 0xf1, 0x0f, 0xbf}, [](Call& c) { names(c).with_family_name(ptr<char>(c.args[0]), ptr<char>(c.args[1])); }, 8, true},
    {0x4d36f0, "create saved employee", {0x8b, 0x44, 0x24, 0x04, 0x56}, create_loaded, 4, true},
    {0x4d3730, "create employee", {0x64, 0xa1, 0x00, 0x00, 0x00}, create_employee, 8, true},
    native<&sim::Employee::person>(0x4d3910, "person of employee", {0x8b, 0x89, 0x14, 0x08, 0x00}, false),
    {0x4d3930, "name of employee", {0xe8, 0xdb, 0xff, 0xff, 0xff}, [](Call& c) { c.r.eax = to_guest(employee(c).person()->name()); }, 0, false},
    native<&sim::Employee::history_or_sum>(0x4d3940, "history of employee", {0x8b, 0x54, 0x24, 0x08, 0x33}, false),
    native<&sim::Employee::usual_wage>(0x4d3990, "usual wage", {0x83, 0xec, 0x08, 0x56, 0x8b}),
    {0x4d3a50, "load employee", {0x56, 0x8b, 0xf1, 0x57, 0x8b}, load_employee, 4, true},
    {0x4d3ba0, "save employee", {0x56, 0x8b, 0xf1, 0x57, 0x8b}, save_employee, 4, true},
    native<&sim::Employee::leave_restaurant>(0x4d3cf0, "leave restaurant", {0x53, 0x55, 0x56, 0x57, 0x8b}),
    native<&sim::Employee::leave_labour_market>(0x4d3e30, "leave labour market", {0x53, 0x56, 0x8b, 0xf1, 0x57}),
    native<&sim::Employee::set_portrait>(0x4d3ef0, "set portrait", {0x8b, 0x44, 0x24, 0x04, 0x89}),
    native<&sim::Employee::skill>(0x4d3f90, "skill", {0x8b, 0x51, 0x04, 0x8b, 0x49}, false),
    native<&sim::Employee::speed>(0x4d3fc0, "speed", {0x8b, 0x51, 0x38, 0x8b, 0x41}, false),
    native<&sim::Employee::health>(0x4d3fe0, "health", {0x8b, 0x41, 0x10, 0x8b, 0x49}, false),
    native<&sim::Employee::ability>(0x4d4000, "ability", {0x51, 0x53, 0x55, 0x56, 0x57}),
    native<&sim::Employee::set_duty>(0x4d4070, "set duty", {0x8a, 0x44, 0x24, 0x04, 0x56}),
    native<&sim::Employee::price_to_entice>(0x4d40d0, "price to entice", {0x8b, 0x51, 0x0c, 0xb8, 0x67}, false),
    native<&sim::Employee::values_changed>(0x4d40f0, "values changed", {0x8b, 0x81, 0x20, 0x08, 0x00}, false),
    native<&sim::Employee::set_motivation>(0x4d4120, "set motivation", {0x8b, 0x44, 0x24, 0x04, 0x89}, false),
    native<&sim::Employee::set_base_skill>(0x4d4130, "set skill", {0x8b, 0x44, 0x24, 0x04, 0x89}, false),
    native<&sim::Employee::set_base_speed>(0x4d4140, "set speed", {0x8b, 0x44, 0x24, 0x04, 0x89}, false),
    native<&sim::Employee::set_base_health>(0x4d4150, "set health", {0x8b, 0x44, 0x24, 0x04, 0x89}, false),
    native<&sim::Employee::set_wage>(0x4d4160, "set wage", {0x8b, 0x44, 0x24, 0x04, 0x89}, false),
    native<&sim::Employee::pass_hour>(0x4d4170, "hour of employee", {0x56, 0x8b, 0xf1, 0x57, 0x8b}),
    native<&sim::Employee::in_training>(0x4d42c0, "in training", {0x8b, 0x41, 0x14, 0x85, 0xc0}, false),
    native<&sim::Employee::in_treatment>(0x4d42e0, "in treatment", {0x8b, 0x41, 0x20, 0x85, 0xc0}, false),
    native<&sim::Employee::is_stable>(0x4d42f0, "is stable", {0x8b, 0x41, 0x14, 0x85, 0xc0}, false),
    native<&sim::Employee::is_getting_worse>(0x4d4310, "is getting worse", {0x8b, 0x41, 0x14, 0x85, 0xc0}, false),
    native<&sim::Employee::price_of>(0x4d4330, "price of measure", {0x8b, 0x44, 0x24, 0x04, 0x83}),
    native<&sim::Employee::apply>(0x4d43a0, "apply measure", {0x8b, 0x44, 0x24, 0x04, 0x56}),
    native<&sim::Employee::record_quarter>(0x4d4480, "record quarter", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    native<&sim::City::add_new_applicant>(0x4d4940, "new applicant", {0x64, 0xa1, 0x00, 0x00, 0x00}),
    native<&sim::City::find_applicant>(0x4d6a90, "find applicant", {0x53, 0x55, 0x8b, 0xe9, 0x56}),
    {0x4d6ad0, "applicant", {0x8b, 0x44, 0x24, 0x04, 0x6a}, [](Call& c) { c.r.eax = to_guest(ref<sim::City>(c.r.ecx).applicants().at<sim::Applicant>(int32_t(c.args[0]))); }, 4, false},
    native<&sim::City::applicants_for>(0x4d6af0, "applicants for profession", {0x6a, 0xff, 0x68, 0x7b, 0x90}),
    native<&sim::City::count_applicants>(0x4d6ba0, "count applicants", {0x51, 0x55, 0x8b, 0xa9, 0xdc}),
    {0x4d6c00, "remove applicant", {0x8b, 0x44, 0x24, 0x04, 0x8b}, [](Call& c) { c.r.eax = ref<sim::City>(c.r.ecx).remove_applicant(ref<sim::Applicant>(c.args[0]).employee.get()); }, 4, true},
    native<&sim::City::remove_applicant>(0x4d6c10, "remove applicant of employee", {0x83, 0xec, 0x08, 0x53, 0x8b}),
};
} // namespace
std::span<const Replacement> employee_functions() { return kFunctions; }
void set_employee_ports() { sim::set_employee_ports(g_ports); }
} // namespace pc2::port
