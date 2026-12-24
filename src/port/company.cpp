#include "sim/company.h"
#include "port/bind.h"
#include "port/guest_io.h"
#include "port/port.h"
#include "port/replacement.h"
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company_ports.h"
#include "sim/furniture_type.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/influence.h"
#include "sim/ingredient.h"
#include "sim/restaurant.h"
#include "sim/warehouse.h"

namespace pc2::port {
using namespace guest;
namespace {
using sim::Company;
using sim::Restaurant;

constexpr addr kSaveVersion = 0x57c668, kStartYear = 0x57dfbc, kMenu = 0x57c5e0, kFiles = 0x57c5d8;
constexpr addr kIngredientNames = 0x583544, kFurnitureNames = 0x583770, kContestNames = 0x5834d4, kFurnitureRecords = 0x56d160, kFurnitureBySprite = 0x57dfdc;

addr at(const void* p) { return to_guest(p); }
addr object(const sim::Object& o, uint32_t offset) { return const_cast<sim::Object&>(o).field<addr>(offset); }  // an object that o points to
addr stream_of(sim::Reader& r) { return static_cast<FileReader&>(r).stream(); }
addr stream_of(sim::Writer& w) { return static_cast<FileWriter&>(w).stream(); }
template <class... A> uint32_t on(addr fn, const void* self, A... args) { return thiscall(fn, at(self), {uint32_t(args)...}); }
template <class... A> double number(addr fn, const void* self, A... args) { on(fn, self, args...); return take_float(); }
constexpr uint32_t kAll = uint32_t(-1);

struct Ports final : sim::CompanyPorts {
    sim::Game& game() { return sim::game(); }
    addr computer_players() { return at(game().computer_players().get()); }
    addr missions() { return at(&game().missions()); }
    addr campaign() { return at(game().players()[0]->campaign().get()); }

    void destroy(void* o) override { if (o) thiscall(ref<addr>(ref<addr>(at(o))), at(o), {1}); }
    int save_version() override { return ref<int32_t>(kSaveVersion); }
    uint32_t start_year() override { return ref<uint32_t>(kStartYear); }

    void pay(Restaurant* r, sim::Expense e, float amount) override { on(0x477e40, r, e, bits(amount), 0, kAll); }
    double sales(Restaurant* r, int32_t year, int32_t quarter) override { return number(0x477f50, r, year, quarter); }
    double income(Restaurant* r, int32_t category, int32_t year, int32_t quarter) override { return number(0x477fe0, r, category, year, quarter); }
    double expenses(Restaurant* r, int32_t category, int32_t year, int32_t quarter) override { return number(0x478090, r, category, year, quarter); }
    int32_t staff_rating(Restaurant* r, int32_t group) override { return int32_t(on(0x4787f0, r, group)); }
    int32_t furniture_rating(Restaurant* r, int32_t group) override { return int32_t(on(0x478be0, r, group)); }
    int32_t menu_rating(Restaurant* r, int32_t group) override { return int32_t(on(0x478320, r, group)); }
    int32_t overall_rating(Restaurant* r, int32_t group) override { return int32_t(on(0x47a3b0, r, group, 0)); }
    int32_t guests(Restaurant* r, int32_t group, int32_t time) override { return int32_t(on(0x47a4f0, r, group, time)); }
    int32_t guests_last_quarter(Restaurant* r) override { return int32_t(on(0x47a540, r, kAll, kAll)); }
    int32_t guests_in_quarter(Restaurant* r, int32_t group, int32_t quarter) override { return int32_t(on(0x47a430, r, group, quarter)); }
    int32_t lured_guests(Restaurant* r) override { return int32_t(on(0x47a820, r, kAll)); }
    int32_t most_guests(Restaurant* r, int32_t time) override { return int32_t(on(0x47a590, r, time)); }
    int32_t most_guests_in_a_quarter(Restaurant* r) override { return int32_t(on(0x47a4a0, r)); }
    double sales_to(Restaurant* r, int32_t group, int32_t time) override { return number(0x47a5d0, r, group, time); }
    double most_sales(Restaurant* r) override { return number(0x47a620, r); }
    double fixed_costs(Restaurant* r, int32_t kind, int32_t quarter) override { return number(0x47a670, r, kind, quarter); }
    double most_fixed_costs(Restaurant* r) override { return number(0x47a7b0, r); }
    int32_t use_of_capacity(Restaurant* r, int32_t kind, int32_t time) override { return int32_t(on(0x47a850, r, kind, time, 1)); }
    int32_t most_use_of_capacity(Restaurant* r) override { return int32_t(on(0x47a8e0, r)); }
    int32_t workers(Restaurant* r, uint32_t profession) override { return int32_t(on(0x47aac0, r, profession)); }
    int32_t ability(sim::Object* worker) override { return int32_t(on(0x4d3f90, worker)); }
    int32_t motivation(sim::Object* worker) override { return int32_t(on(0x4d3fc0, worker)); }
    void dismiss_manager(Restaurant* r) override {
        const uint32_t position = on(0x47c370, r, r->manager());
        on(0x47a9d0, r, r->workers().find(int32_t(position)), 0);
    }
    void menu_changed(Restaurant* r) override { on(0x47ee50, r); }
    void work_hour(Restaurant* r, int32_t hour) override { on(0x4773a0, r, hour); }
    void close_quarter(Restaurant* r, bool year_ends) override { on(0x477850, r, year_ends); }
    void load(Restaurant* r, sim::Reader& in, Company* owner) override { on(0x477000, r, stream_of(in), at(owner)); }
    void save(Restaurant* r, sim::Writer& out) override { on(0x47b9e0, r, stream_of(out)); }

    bool supplies(sim::Warehouse* w, int32_t restaurant) override { return uint8_t(on(0x514220, w, restaurant)); }
    void start_supply(sim::Warehouse* w, int32_t restaurant) override { on(0x5141c0, w, restaurant); }
    void stop_supply(sim::Warehouse* w, Restaurant* r) override { on(0x514080, w, at(r)); }
    void work_hour(sim::Warehouse* w, int32_t hour) override { on(0x513f50, w, hour); }
    void close_quarter(sim::Warehouse* w) override { on(0x5140e0, w); }
    void load(sim::Warehouse* w, sim::Reader& in) override { on(0x513c90, w, stream_of(in)); }
    void save(sim::Warehouse* w, sim::Writer& out) override { on(0x513e50, w, stream_of(out)); }

    void create_advertising(sim::Advertising* a, sim::Advertising::Kind kind) override { on(0x50f630, a); on(0x50fb40, a, kind); }
    void set_running(sim::Advertising* a, bool running, int32_t company) override { on(0x50fb70, a, running, company); }
    int32_t effect_on_group(sim::Advertising* a, int32_t company, int32_t group) override { return int32_t(on(0x50f870, a, company, group)); }
    void send_advertiser_home(Restaurant* r) override { call(0x4d5580, {at(r)}); }
    void warn_of_bad_advertising() override {
        constexpr uint32_t kThisWarning = 2;
        if (on(0x48c000, &game(), kThisWarning)) return;
        on(0x48c040, &game(), show(ref<addr>(0x5825b8), ref<addr>(0x582860)), kThisWarning);
    }
    void load(sim::Advertising* a, sim::Reader& in) override { on(0x50f690, a, stream_of(in)); }
    void save(sim::Advertising* a, sim::Writer& out) override { on(0x50f6b0, a, stream_of(out)); }

    void create_recipe(sim::Recipe* r) override { on(0x50fc20, r, 0, 0); }
    void invent_recipe(sim::Recipe* r, int32_t company, int32_t group, int32_t city, int32_t variant) override { on(0x510c90, r, company, group, 2, city, variant); }
    void forget_recipe(sim::Recipe* r) override { call(0x49f190, {at(r)}); }
    int32_t rating(sim::Recipe* r, int32_t group) override { return int32_t(on(0x513980, r, group)); }
    int32_t sold(sim::Recipe* r, int32_t quarter) override { return int32_t(on(0x5101d0, r, quarter, 0, kAll)); }
    double earned(sim::Recipe* r, int32_t quarter, int32_t group) override { return number(0x510030, r, quarter, group); }
    int32_t most_sold_in_a_quarter(sim::Recipe* r, const uint8_t* groups) override { return int32_t(on(0x510400, r, at(groups))); }
    double most_earned_in_a_quarter(sim::Recipe* r, const uint8_t* groups) override { return number(0x510460, r, at(groups)); }
    const char* contest_name(int32_t group) override { return ptr<char>(ref<addr>(kContestNames + uint32_t(group) * 4)); }
    void load(sim::Recipe* r, sim::Reader& in) override { on(0x50fc20, r, stream_of(in), 1); }
    void save(sim::Recipe* r, sim::Writer& out) override { on(0x510640, r, stream_of(out), 1); }

    bool is_gone(sim::Person* p) override { return on(0x50dbd0, p); }
    void dress(sim::Person* p) override { on(0x50b6d0, p, kAll); }
    void move_to(sim::Person* p, sim::Building* home) override { on(0x50a080, p, at(home)); }
    void live_in(sim::Person* p, sim::Building* home) override { on(0x50a0b0, p, 0x1c, at(home)); }
    void live_somewhere(sim::Person* p) override { on(0x50a0b0, p, 0x17, 0); }
    void send_home(sim::Person* p) override { on(0x507e20, p, 5, at(p->home().get())); }
    void set_task(sim::Person* p, sim::Task t) override { on(0x50e850, p, t); }
    void stop_task(sim::Person* p) override { on(0x50bc40, p); }
    void send_to_demand(sim::Person* p, Restaurant* r) override { on(0x50bf00, p, at(r)); }
    void send_everybody_out(sim::Building* b) override { on(0x48c220, &game(), at(b), 1, 0); }

    sim::Building* building_at(sim::City& c, int32_t place) override { return ptr<sim::Building>(on(0x4d7600, &c, place)); }
    sim::List* buildings_of(sim::City& c, int32_t kind) override { return ptr<sim::List>(on(0x4d59c0, &c, kind, 0, 0)); }
    int32_t x_of(sim::Building* b) override { return int32_t(on(0x4d2320, b)); }
    int32_t y_of(sim::Building* b) override { return int32_t(on(0x4d2360, b)); }
    int32_t mayor(sim::City& c) override { return int32_t(on(0x4d8090, &c)); }
    void make_favourite(sim::City& c, int32_t group, int32_t ingredient) override { on(0x4da810, &c, group, ingredient); }
    void redraw(sim::City& c, sim::Building* b) override { on(0x4dc720, &c, at(b), kAll); }
    void paint_poster(sim::City& c, bool shown, sim::Building* b, Company* owner) override { on(0x4dc540, &c, shown, at(b), at(owner)); }
    void set_up_in(sim::City& c, Company* company) override { on(0x4dc0f0, &c, at(company)); }
    void give_up_headquarters(sim::City& c, sim::Building* b, bool for_good) override {
        if (for_good) on(0x4d77b0, &c, at(b), 7, kAll, 0x23, kAll);
        else on(0x4dc9a0, &c, at(b), 0);
    }

    void move_reserve_to_cash(Company* c) override { thiscall(0x5003e0, computer_players(), {at(c)}); }
    void give_up(Company* c) override { thiscall(0x4fca30, computer_players(), {at(c)}); }
    void invent_missing_recipe(int32_t player) override { thiscall(0x4fc290, computer_players(), {uint32_t(player)}); }
    void choose_menu(int32_t player) override { thiscall(0x4fc3b0, computer_players(), {uint32_t(player)}); }
    void count_income_for_missions(int32_t amount) override {
        constexpr uint32_t kEarnMoney = 0x14, kEarnMoneyInTime = 0x17;
        for (const uint32_t kind : {kEarnMoney, kEarnMoneyInTime}) thiscall(0x503250, missions(), {kind, kAll});
        for (const uint32_t kind : {kEarnMoney, kEarnMoneyInTime}) thiscall(0x502f10, missions(), {kind, uint32_t(amount), kAll});
    }
    void count_quarter_for_campaign() override { thiscall(0x4f5fc0, campaign()); }
    void count_protection_for_campaign(int32_t amount) override {
        constexpr int32_t kGoal = sim::Campaign::kProtectionMoney;
        thiscall(0x4f5f70, campaign(), {uint32_t(kGoal), uint32_t(game().players()[0]->campaign()->progress()[kGoal] + amount)});
    }
    void lose_campaign() override { call(0x4f6b50); }
    void end_own_game() override { thiscall(0x528190, ref<addr>(kMenu), {0xfffe797d, 0}); }

    void read_data_file(const char* name, const std::function<void(sim::Reader&)>& read) override {
        struct DataFile final : sim::Reader {
            addr handle;
            void read(void* to, uint32_t bytes) override { thiscall(0x402750, ref<addr>(kFiles), {at(to), bytes, handle}); }
            void fail() override {}
        } file;
        std::strcpy(&scratch<char>(), name);
        file.handle = thiscall(0x402290, ref<addr>(kFiles), {at(&scratch<char>()), 1});
        read(file);
        thiscall(0x402990, ref<addr>(kFiles), {file.handle});
    }
    const char* ingredient_name(int32_t n) override { return ptr<char>(ref<addr>(kIngredientNames + uint32_t(n) * 4)); }
    const char* furniture_name(int32_t n) override { return ptr<char>(ref<addr>(kFurnitureNames + uint32_t(n) * 4)); }
    const std::byte* furniture_records() override { return ptr<std::byte>(kFurnitureRecords); }
    sim::Ptr<sim::FurnitureType>* furniture_by_sprite() override { return ptr<sim::Ptr<sim::FurnitureType>>(kFurnitureBySprite); }

    void lock_game() override { on(0x486be0, &game(), 0); }
    void unlock_game() override { on(0x486e00, &game()); }
    static addr text_at(sim::Text t) {
        switch (t) {
        case sim::Text::Blank: return ref<addr>(0x582e4c);
        case sim::Text::Overdrawn: return ref<addr>(0x581fd8);
        case sim::Text::OverdrawnWarning: return ref<addr>(0x582de4);
        case sim::Text::OverdrawnLastWarning: return ref<addr>(0x582d80);
        case sim::Text::Attack: return ref<addr>(0x582ce8);
        case sim::Text::Annoyances: return ref<addr>(0x58114c);
        }
        return 0;
    }
    const char* text(sim::Text t) override { return ptr<char>(text_at(t)); }
    const char* task_name(sim::Task t) override {
        using enum sim::Task;
        addr name = 0;
        switch (t) {
        case CauseTrouble: name = 0x582bc4; break;
        case Graffiti: name = 0x582024; break;
        case Rats: name = 0x58200c; break;
        case BombHeadquarters: name = 0x582698; break;
        case AttackHeadquarters: name = 0x580e1c; break;
        case Cockroaches: name = 0x5827c4; break;
        case Woodworms: name = 0x582fa4; break;
        case StinkBomb: name = 0x581788; break;
        case Kidnapping: name = 0x580f4c; break;
        case DestroyEverything: name = 0x582398; break;
        case Attack: name = 0x5828a8; break;
        case Bomb: name = 0x582a70; break;
        case DemandProtectionMoney: case CollectProtectionMoney: name = 0x582918; break;
        case BombWarehouse: name = 0x582aac; break;
        default: return nullptr;
        }
        return ptr<char>(ref<addr>(name));
    }
    uint32_t show(addr title, addr text) { return call(0x48bf90, {at(&game()), kAll, 5, kAll, kAll, 0, title, text}); }
    void message(sim::Text title, sim::Text text) override { show(text_at(title), text_at(text)); }
    void notify(sim::Window w, sim::Notice n) override {
        const addr window = object(game(), w == sim::Window::Main ? 0x25c : 0x264);
        if (!window) return;
        uint32_t message = 0;
        switch (n) {
        case sim::Notice::MoneyChanged: message = 0xfffe79b8; break;
        case sim::Notice::MenuChanged: message = 0xfffe79a8; break;
        case sim::Notice::SupplyChanged: message = 0xfffe79a7; break;
        case sim::Notice::CompanyChanged: message = 0xfffe79e9; break;
        case sim::Notice::OwnCompanyChanged: message = 0xfffe79d7; break;
        }
        thiscall(0x5301c0, window, {message, 0x23, 0});
    }
    // The money on the screen counts to its new value.
    addr money_display() { return object(game(), 0x2d9c); }
    static void show_money(addr display, int64_t value, bool counting) { thiscall(0x54bf70, display, {uint32_t(value), uint32_t(value >> 32), counting}); }
    static int64_t shown_money(addr display) { int64_t v; std::memcpy(&v, ptr(display + 0x1b0), sizeof v); return v; }
    void show_payment(double before, float amount) override {
        const addr display = money_display();
        if (!display) return;
        const uint64_t b = std::bit_cast<uint64_t>(before);
        thiscall(0x54bf50, display, {uint32_t(b), uint32_t(b >> 32), 0});
        show_money(display, shown_money(display) - int64_t(amount), true);
    }
    void show_income(double before, float amount) override {
        const addr display = money_display();
        if (!display) return;
        show_money(display, int64_t(before), false);
        show_money(display, shown_money(display) + int64_t(amount), true);
    }
} g_ports;

// Functions that take one of the original's streams, or work on more than one object.
void load(Call& c) { FileReader in(c.args[0]); c.r.eax = at(ref<Company>(c.r.ecx).load(in)); }
void read(Call& c) { FileReader in(c.args[0]); ref<Company>(c.r.ecx).read(in); }
void save(Call& c) { FileWriter out(c.args[0]); ref<Company>(c.r.ecx).save(out); }
void load_statement(Call& c) {
    auto& s = ref<sim::Statement>(c.r.ecx);
    if (c.args[0]) { FileReader in(c.args[0]); s.load(in); }
    else s.vtable = sim::host().vtable(sim::Class::Statement);
    c.r.eax = c.r.ecx;
}
void read_statement(Call& c) { FileReader in(c.args[0]); ref<sim::Statement>(c.r.ecx).read(in); }
void save_statement(Call& c) { FileWriter out(c.args[0]); ref<sim::Statement>(c.r.ecx).write(out); }
void load_influence(Call& c) { FileReader in(c.args[0]); c.r.eax = at(ref<sim::Influence>(c.r.ecx).load(in)); }
void read_influence(Call& c) { FileReader in(c.args[0]); ref<sim::Influence>(c.r.ecx).read(in); }
void save_influence(Call& c) { FileWriter out(c.args[0]); ref<sim::Influence>(c.r.ecx).save(out); }
void free_influence(Call& c) {
    if (c.args[0] & 1) sim::host().release(ptr(c.r.ecx));
    c.r.eax = c.r.ecx;
}
void create_furniture(Call& c) { sim::create_furniture_types(ref<sim::Game>(c.r.ecx).furniture_types()); }
void create_ingredients(Call& c) { sim::create_ingredients(ref<sim::Game>(c.r.ecx)); }
void furniture_of_sprite(Call& c) { c.r.eax = at(sim::furniture_type_of(int32_t(c.args[0]))); }

constexpr Replacement kFunctions[] = {
    {0x401000, "load statement", {0x8b, 0x44, 0x24, 0x04, 0x56}, load_statement, 4, true},
    native<&sim::Statement::create>(0x401040, "statement of a company", {0x53, 0x55, 0x8b, 0xd9, 0x56}),
    native<&sim::Statement::create_for_restaurant>(0x4010f0, "statement of a restaurant", {0x53, 0x56, 0x8b, 0xf1, 0x57}),
    native<&sim::Statement::total_income>(0x401150, "all income of a statement", {0xd9, 0x05, 0xe4, 0xc2, 0x55}),
    native<&sim::Statement::total_expenses>(0x401170, "all expenses of a statement", {0xd9, 0x05, 0xe4, 0xc2, 0x55}),
    {0x401190, "read statement", {0x56, 0x8b, 0xf1, 0x57, 0x8b}, read_statement, 4, true},
    {0x401200, "save statement", {0x56, 0x8b, 0xf1, 0x57, 0x8b}, save_statement, 4, true},
    native<&Company::create>(0x4dd6b0, "create company", {0x6a, 0xff, 0x68, 0xf8, 0x92}),
    native<&Company::destroy_and_free>(0x4dd8d0, "delete company", {0x56, 0x8b, 0xf1, 0xe8, 0xb8}),
    native<&Company::start_campaign>(0x4dd8f0, "first recipes of a company", {0x6a, 0xff, 0x68, 0x31, 0x93}),
    native<&Company::add_restaurant>(0x4ddb80, "add restaurant", {0x64, 0xa1, 0x00, 0x00, 0x00}),
    native<&Company::remove_restaurant>(0x4ddc10, "remove restaurant", {0x53, 0x55, 0x56, 0x57, 0x8b}),
    native<&Company::remove_warehouse>(0x4ddca0, "remove warehouse", {0x8b, 0x44, 0x24, 0x04, 0x81}),
    native<&Company::player>(0x4ddcc0, "player of a company", {0x8b, 0x41, 0x4c, 0x8b, 0x0d}, false),
    native<&Company::statement>(0x4ddce0, "statement of a quarter", {0x53, 0x55, 0x8b, 0xa9, 0x78}, false),
    native<&Company::menu_changed>(0x4ddd20, "menu changed", {0x56, 0x57, 0x8b, 0xf9, 0x33}),
    native<&Company::remove_recipe>(0x4ddd60, "remove recipe", {0x51, 0x53, 0x55, 0x56, 0x57}),
    native<&Company::recipes_on_menu>(0x4ddde0, "recipes on the menu", {0x51, 0x55, 0x8b, 0xa9, 0x24}),
    native<&Company::recipe_on_menu>(0x4dde30, "recipe on the menu", {0x53, 0x55, 0x8b, 0xa9, 0x24}),
    native<&Company::position_of_recipe>(0x4dde70, "position of a recipe", {0x53, 0x8b, 0x99, 0x24, 0x01}),
    native<&Company::menu_position_of>(0x4ddeb0, "position on the menu", {0x51, 0x53, 0x8b, 0x99, 0x24}),
    native<&Company::sales_share>(0x4ddf10, "share of the sales", {0x51, 0xa1, 0x70, 0xc6, 0x57}),
    native<&Company::most_sold_to>(0x4ddfb0, "recipe sold most", {0x83, 0xec, 0x08, 0x53, 0x55}),
    native<&Company::best_earner_with>(0x4de030, "recipe that earns most", {0x83, 0xec, 0x08, 0x53, 0x55}),
    native<&Company::most_guests>(0x4de0d0, "most guests", {0x55, 0x8b, 0xe9, 0x8b, 0x4c}),
    native<&Company::most_guests_in_a_quarter>(0x4de120, "most guests in a quarter", {0x53, 0x55, 0x8b, 0xe9, 0x57}),
    native<&Company::guests>(0x4de1a0, "guests by group and time", {0x8b, 0x44, 0x24, 0x0c, 0x53}),
    native<&Company::guests_in_quarter>(0x4de210, "guests by group and quarter", {0x8b, 0x44, 0x24, 0x0c, 0x53}),
    native<&Company::sales>(0x4de280, "sales by group and time", {0x51, 0x8b, 0x44, 0x24, 0x10}),
    native<&Company::most_sales>(0x4de300, "most sales", {0x51, 0x53, 0x8b, 0xd9, 0x8b}),
    native<&Company::most_dish_sales>(0x4de360, "most sales of a dish", {0x83, 0xec, 0x14, 0xa1, 0x70}),
    native<&Company::dish_sales>(0x4de470, "sales of a dish", {0x51, 0x8b, 0x44, 0x24, 0x10}),
    native<&Company::fixed_costs>(0x4de4f0, "fixed costs", {0x51, 0x8b, 0x44, 0x24, 0x10}),
    native<&Company::most_fixed_costs>(0x4de570, "highest fixed costs", {0x51, 0x53, 0x8b, 0xd9, 0x8b}),
    native<&Company::use_of_capacity>(0x4de600, "use of capacity", {0x8b, 0x44, 0x24, 0x0c, 0x53}),
    native<&Company::most_use_of_capacity>(0x4de670, "highest use of capacity", {0x55, 0x8b, 0xe9, 0x8b, 0x4c}),
    native<&Company::restaurants_of_size>(0x4de6c0, "restaurants of a size", {0x51, 0x53, 0x8b, 0xd9, 0x56}),
    native<&Company::built_restaurants>(0x4de710, "own buildings", {0x55, 0x56, 0x57, 0x8b, 0xf9}),
    native<&Company::close_quarter>(0x4de760, "company at the end of a quarter", {0x6a, 0xff, 0x68, 0xdb, 0x93}),
    native<&Company::add_score>(0x4dec10, "points of a quarter", {0x51, 0x56, 0x57, 0x8b, 0xf1}),
    native<&Company::open_statement>(0x4e0170, "open statement", {0x6a, 0xff, 0x68, 0xfb, 0x93}),
    native<&Company::work_hour>(0x4e0200, "hour of a company", {0x55, 0x8b, 0xec, 0x83, 0xe4}),
    native<&Company::workers>(0x4e0830, "workers of a profession", {0x53, 0x56, 0x57, 0x8b, 0xf9}),
    native<&Company::statement_name>(0x4e0880, "restaurant name of a quarter", {0x51, 0x8b, 0x91, 0x78, 0x01}),
    native<&Company::income_with_restaurants>(0x4e0920, "income with restaurants", {0x51, 0xd9, 0x05, 0xe4, 0xc2}),
    native<&Company::income>(0x4e09e0, "income", {0x83, 0xec, 0x08, 0x8b, 0x81}),
    native<&Company::expenses>(0x4e0aa0, "expenses", {0x83, 0xec, 0x08, 0x8b, 0x81}),
    native<&Company::pay>(0x4e0b60, "pay", {0x57, 0x8b, 0xf9, 0x8b, 0x4c}),
    native<&Company::earn>(0x4e0c40, "earn", {0x53, 0x56, 0x8b, 0x74, 0x24}),
    native<&Company::profit>(0x4e0df0, "profit", {0x83, 0xec, 0x0c, 0x8b, 0x81}),
    native<&Company::rarest_group>(0x4e0e90, "group with the fewest recipes", {0x83, 0xec, 0x20, 0x33, 0xc0}),
    native<&Company::uses>(0x4e0f10, "recipe is in use", {0x8b, 0x44, 0x24, 0x04, 0x8a}),
    native<&Company::is_special>(0x4e0f40, "recipe is special somewhere", {0x53, 0x55, 0x8b, 0xa9, 0x5c}),
    {0x4e1540, "save company", {0x83, 0xec, 0x08, 0x53, 0x55}, save, 4, true},
    native<&Company::destroy>(0x4e1990, "destroy company", {0x6a, 0xff, 0x68, 0xc2, 0x94}),
    {0x4ddab0, "load company", {0x6a, 0xff, 0x68, 0xa2, 0x93}, load, 4, true},
    {0x4e0f90, "read company", {0x64, 0xa1, 0x00, 0x00, 0x00}, read, 4, true},
    native<&Company::forget_sales>(0x4e1b80, "forget sales", {0x56, 0x57, 0x8b, 0xf9, 0x33}),
    native<&Company::slow_sellers>(0x4e1bc0, "slow sellers", {0x6a, 0xff, 0x68, 0xdb, 0x94}),
    native<&Company::available>(0x4e1d40, "available staff", {0x51, 0x55, 0x8b, 0xa9, 0xcc}),
    native<&Company::available_away>(0x4e1db0, "staff away from home", {0x83, 0xec, 0x08, 0x53, 0x8b}),
    native<&Company::find_idle>(0x4e1e40, "find idle staff", {0x51, 0x8b, 0x81, 0xcc, 0x01}),
    native<&Company::idle>(0x4e1ee0, "idle staff", {0x83, 0xec, 0x08, 0x8b, 0x91}),
    native<&Company::employee>(0x4e1f70, "employee of a person", {0x51, 0x8b, 0x81, 0xcc, 0x01}),
    native<&Company::weakest_idle>(0x4e1fe0, "weakest idle staff", {0x83, 0xec, 0x08, 0x8b, 0x91}),
    native<&Company::hire>(0x4e2080, "hire", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    native<&Company::dismiss>(0x4e2110, "dismiss", {0x51, 0xa1, 0x70, 0xc6, 0x57}),
    native<&Company::lose>(0x4e21d0, "lose a person", {0x51, 0xa1, 0x70, 0xc6, 0x57}),
    native<&Company::colour_index>(0x4e2250, "colour of a company", {0x8b, 0x91, 0xdc, 0x01, 0x00}),
    native<&Company::level>(0x4e2280, "level of the headquarters", {0x56, 0x8b, 0xf1, 0x8b, 0x86}, false),
    native<&Company::supply_from>(0x4e22c0, "choose warehouse", {0x55, 0x8b, 0x6c, 0x24, 0x08}),
    native<&Company::warehouse_in>(0x4e2330, "warehouse in a building", {0x53, 0x55, 0x8b, 0xa9, 0x94}),
    native<&Company::position_of_warehouse>(0x4e2370, "position of a warehouse", {0x53, 0x8b, 0x99, 0x94, 0x01}),
    native<&Company::warehouse_for>(0x4e23b0, "warehouse of a restaurant", {0x8b, 0x44, 0x24, 0x04, 0x53}),
    native<&Company::ingredient_price>(0x4e2410, "price of ingredients", {0x6a, 0xff, 0x68, 0xf8, 0x94}),
    native<&Company::collect_warehouses>(0x4e2570, "warehouses of a supplier", {0x55, 0x8b, 0xa9, 0x94, 0x01}),
    native<&Company::trait>(0x4e25b0, "strength of staff", {0x8b, 0x54, 0x24, 0x04, 0x33}),
    native<&Company::guards_of>(0x4e2750, "guards of a restaurant", {0x51, 0x55, 0x8b, 0xe9, 0x56}),
    native<&Company::staff_inside>(0x4e27d0, "staff inside", {0x51, 0x55, 0x8b, 0xe9, 0x56}),
    native<&Company::guard_of>(0x4e2860, "guard of a restaurant", {0x51, 0x8b, 0x81, 0xcc, 0x01}),
    native<&Company::train_gangsters>(0x4e28e0, "train gangsters", {0x56, 0x57, 0x8b, 0xf9, 0x33}),
    native<&Company::train_thugs>(0x4e2950, "train thugs", {0x56, 0x57, 0x8b, 0xf9, 0x33}),
    native<&Company::train_guards>(0x4e29b0, "train guards", {0x56, 0x57, 0x8b, 0xf9, 0x33}),
    native<&Company::usual_supplier>(0x4e2a20, "usual supplier", {0x83, 0xec, 0x14, 0x55, 0x57}),
    native<&Company::favourite_ingredients>(0x4e2a90, "favourite ingredients", {0x81, 0xec, 0xb0, 0x02, 0x00}),
    native<&Company::favourite_flavour>(0x4e2b70, "favourite flavour", {0x83, 0xec, 0x1c, 0x33, 0xc0}),
    native<&Company::most_sold>(0x4e2c40, "most sold recipe", {0x51, 0x8b, 0x81, 0x24, 0x01}),
    native<&Company::all_sold>(0x4e2ca0, "all sold pizzas", {0x53, 0x56, 0x57, 0x8b, 0xf9}),
    native<&Company::average_worker>(0x4e2d00, "average worker", {0x83, 0xec, 0x10, 0x8b, 0x81}),
    native<&Company::dismiss_person>(0x4e2dc0, "dismiss a person", {0x51, 0x8b, 0x81, 0xcc, 0x01}),
    native<&Company::has_staff_at>(0x4e2e40, "has staff at a building", {0x51, 0x53, 0x55, 0x8b, 0x6c}),
    native<&Company::staff_report>(0x4e2f30, "staff report", {0x81, 0xec, 0x80, 0x00, 0x00}),
    native<&Company::staff_report_for>(0x4e33a0, "staff report for a page", {0x8b, 0x44, 0x24, 0x08, 0x56}),
    native<&Company::put_on_menu>(0x4e3460, "put on the menu", {0x8b, 0x44, 0x24, 0x04, 0x85}),
    native<&Company::advertising_of>(0x4e34a0, "advertising of a restaurant", {0x53, 0x8b, 0x99, 0x40, 0x01}),
    native<&Company::company_advertising>(0x4e34e0, "company advertising", {0x53, 0x8b, 0x99, 0x40, 0x01}),
    native<&Company::poster_on>(0x4e3510, "poster on a building", {0x53, 0x8b, 0x99, 0x40, 0x01}),
    native<&Company::restaurant_nearest_to>(0x4e3550, "nearest restaurant", {0x83, 0xec, 0x0c, 0x53, 0x55}),
    native<&Company::guard_training_price>(0x4e3610, "price of guard training", {0x8b, 0x41, 0x64, 0x83, 0xf8}),
    native<&Company::buy_guard_training>(0x4e3660, "buy guard training", {0x51, 0xa1, 0x70, 0xc6, 0x57}),
    native<&Company::most_staff>(0x4e3730, "most staff", {0xe8, 0x4b, 0xeb, 0xff, 0xff}),
    native<&Company::profit_of_last_year>(0x4e3780, "profit of the last year", {0x83, 0xec, 0x0c, 0xa1, 0x70}),
    native<&Company::thug_training_price>(0x4e3820, "price of thug training", {0x56, 0x8b, 0xf1, 0x57, 0x8b}),
    native<&Company::gangster_training_price>(0x4e3890, "price of gangster training", {0x56, 0x8b, 0xf1, 0x57, 0x8b}),
    native<&Company::go_bankrupt>(0x4e3900, "company gives up", {0x51, 0x53, 0x55, 0x56, 0x57}),
    native<&Company::stop_advertising>(0x4e3ab0, "stop advertising", {0x55, 0x56, 0x8b, 0x74, 0x24}),
    native<&Company::show_posters>(0x4e3b70, "show posters", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    native<&Company::forget_overdraft>(0x4e3be0, "forget overdraft", {0xdd, 0x81, 0x08, 0x01, 0x00}),
    native<&Company::prepare_contest_recipe>(0x4e3c00, "prepare contest recipe", {0x6a, 0xff, 0x68, 0x26, 0x95}),
    native<&Company::demand_protection>(0x4e3d30, "demand protection money", {0x8b, 0x54, 0x24, 0x08, 0x56}),
    native<&Company::end_protection>(0x4e3d80, "end protection", {0x8b, 0x44, 0x24, 0x08, 0x53}),
    native<&Company::start_protection>(0x4e3dd0, "start protection", {0x8b, 0x44, 0x24, 0x04, 0x33}),
    native<&sim::recall_collectors>(0x4e3df0, "recall collectors", {0x8b, 0x0d, 0x70, 0xc6, 0x57}),
    native<&Company::best_unused_for>(0x4e3e80, "best unused recipe", {0x83, 0xec, 0x08, 0x8b, 0x81}),
    native<&Company::average_rating>(0x4e3f00, "average rating", {0x53, 0x56, 0x57, 0x8b, 0xb9}),
    native<&Company::lose_attraction>(0x4e3f50, "lose attraction", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    native<&sim::FurnitureType::price>(0x4e4060, "price of furniture", {0x55, 0x8b, 0xec, 0x83, 0xe4}),
    native<&sim::FurnitureType::get_size>(0x4e4160, "size of furniture", {0x8b, 0x54, 0x24, 0x04, 0x8b}),
    native<&sim::FurnitureType::directions>(0x4e4180, "directions of furniture", {0x33, 0xc0, 0x83, 0xc1, 0x78}),
    native<&sim::FurnitureType::sprites_of>(0x4e41a0, "sprites of a direction", {0x8b, 0x54, 0x24, 0x04, 0x33}),
    native<&sim::FurnitureType::position_of_sprite>(0x4e42c0, "position of a sprite", {0x8b, 0x54, 0x24, 0x08, 0x56}),
    {0x4e4140, "furniture of a sprite", {0x8b, 0x44, 0x24, 0x04, 0x85}, furniture_of_sprite, 0, true},   // the caller removes the argument
    {0x4e41c0, "create furniture types", {0x83, 0xec, 0x10, 0x89, 0x4c}, create_furniture, 0, true},
    native<&sim::Influence::create>(0x4e42f0, "create influence", {0x8b, 0x44, 0x24, 0x04, 0x56}),
    native<&sim::Influence::create_unowned>(0x4e4340, "create influence without owner", {0x8b, 0x44, 0x24, 0x04, 0x56}),
    {0x4e4320, "delete influence", {0x56, 0x8b, 0xf1, 0xe8, 0x68}, free_influence, 4, true},
    {0x4e4370, "load influence", {0x8b, 0x44, 0x24, 0x04, 0x56}, load_influence, 4, true},
    {0x4e4440, "read influence", {0x56, 0x8b, 0xf1, 0x57, 0x8b}, read_influence, 4, true},
    {0x4e43f0, "save influence", {0x56, 0x8b, 0xf1, 0x57, 0x8b}, save_influence, 4, true},
    native<&sim::Influence::set_size>(0x4e43a0, "set size of influence", {0x8b, 0x44, 0x24, 0x04, 0x83}),
    native<&sim::Influence::radius>(0x4e4490, "radius of influence", {0x83, 0xec, 0x08, 0x53, 0x56}),
    native<&sim::Influence::count_medals>(0x4e45e0, "medals of influence", {0x53, 0x55, 0x56, 0x8b, 0xf1}),
    native<&sim::Influence::push>(0x4e4670, "advertising of influence", {0xdd, 0x44, 0x24, 0x0c, 0xdc}),
    native<&sim::Influence::fade>(0x4e46f0, "hour of influence", {0x8a, 0x41, 0x1c, 0x33, 0xd2}),
    native<&sim::Influence::set_company>(0x4e4760, "set company of influence", {0x8b, 0x44, 0x24, 0x04, 0x89}, false),
    native<&sim::Ingredient::best_cut>(0x4e47e0, "best cut of an ingredient", {0x56, 0x57, 0x32, 0xc0, 0xbf}),
    native<&sim::Ingredient::any_cut>(0x4e4810, "any cut of an ingredient", {0x83, 0xec, 0x10, 0xb8, 0x01}),
    {0x4e4930, "create ingredients", {0x55, 0x8b, 0xec, 0x83, 0xe4}, create_ingredients, 0, true},
};
} // namespace

std::span<const Replacement> company_functions() { return kFunctions; }
void install_company_ports() { sim::set_company_ports(g_ports); }
void install_company() { install(company_functions()); }
} // namespace pc2::port
