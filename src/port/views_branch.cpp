// The pages of a restaurant and of the recipes.
#include "sim/branch_views.h"
#include <cstring>
#include "port/guest_io.h"
#include "port/port.h"
#include "port/views.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/gui_ports.h"
#include "sim/host.h"
#include "sim/missions.h"
#include "sim/person.h"
#include "sim/restaurant.h"
#include "game/internal.h"

namespace pc2::port {
using namespace guest;
namespace {
using namespace sim;
using sim::Ptr;
constexpr addr kGame = 0x57c670, kMenu = 0x57c5e0, kPortraits = 0x57c5ec, kFileVersion = 0x57c668, kShareMode = 0x55cc38;
constexpr uint32_t kMoneyDisplay = 0x2d9c;                  // of the game object
addr at(const void* p) { return to_guest(p); }
addr game_at() { return ref<addr>(kGame); }
addr money_display() { return ref<addr>(game_at() + kMoneyDisplay); }
double result(uint32_t) { return take_float(); }            // of a call
template <class T> T& var(addr a) { return ref<T>(a); }

RecipeOrder order(addr positions, addr first, addr marked) { return {var<Ptr<int32_t>>(positions), var<int32_t>(first), var<int32_t>(marked)}; }
BranchViews views_in_memory() {
    return {
        .balance_of = var<Ptr<Restaurant>>(0x57c69c),
        .furnishing = {var<Ptr<Restaurant>>(0x57c6a0), var<int32_t>(0x57c6a4), var<int32_t>(0x57c6a8), var<int32_t>(0x57c6ac), var<int32_t>(0x568404)},
        .information = {var<Ptr<gui::Font>>(0x57c6b0), ptr<int32_t>(0x568628)},
        .decorator = {var<Ptr<Restaurant>>(0x57c6b4), var<int32_t>(0x57c6b8), var<int32_t>(0x57c6bc), var<int32_t>(0x57c6c0), var<int32_t>(0x57c6c4), var<int32_t>(0x57c6c8)},
        .managed = var<Ptr<Restaurant>>(0x57c6cc),
        .staff = {var<Ptr<Company>>(0x57c6d0), var<int32_t>(0x568728), var<int32_t>(0x57c6d4), var<int32_t>(0x56872c)},
        .hiring = {var<int32_t>(0x57c6d8), var<int32_t>(0x57c6dc), ptr<Ptr<List>>(0x57c6e0), var<Ptr<Applicant>>(0x57c6f0), var<Ptr<Person>>(0x57c6f4), var<int32_t>(0x568790)},
        .menu = {order(0x57c714, 0x57c6f8, 0x57c70c), var<Ptr<Company>>(0x57c700), var<int32_t>(0x57c704), var<int32_t>(0x57c708), var<Ptr<List>>(0x57c710)},
        .advertising = {var<uint8_t>(0x57c718), ptr<int32_t>(0x57c71c), ptr<int32_t>(0x57c884), var<Ptr<AdCampaign>>(0x57c9ec), var<int32_t>(0x57c9f0)},
        .book = {var<Deletion>(0x57c9f4), var<int32_t>(0x57c9f8), order(0x57ca08, 0x57ca00, 0x57c9fc), var<Ptr<List>>(0x57ca04)},
        .editor = {var<int32_t>(0x568910), var<int32_t>(0x568914), var<int32_t>(0x57ca28), var<int32_t>(0x57ca14), var<int32_t>(0x57ca18), var<Ptr<List>>(0x57ca20),
                   var<int32_t>(0x57ca24), var<int32_t>(0x57ca10), var<Ptr<Recipe>>(0x57cda0)},
        .contest_editor = {var<int32_t>(0x568af8), var<int32_t>(0x568af4), var<int32_t>(0x57cacc), var<int32_t>(0x57cabc), var<int32_t>(0x57cac0), var<Ptr<List>>(0x57cac8),
                           var<int32_t>(0x57cad0), var<int32_t>(0x57cab8), var<Ptr<Recipe>>(0x57cac4)},
        .holds_ingredient = var<uint8_t>(0x57ca2c),
        .new_recipe_is_empty = var<uint8_t>(0x57ca1c),
        .inventor = {var<int32_t>(0x57ca30), var<int32_t>(0x57ca34), var<float>(0x57ca38), var<int32_t>(0x568994)},
        .card = {order(0x57ca94, 0x57ca40, 0x57ca90), var<int32_t>(0x57ca44), var<int32_t>(0x57ca48), ptr<char>(0x57ca4c), var<Ptr<List>>(0x57ca8c), var<uint8_t>(0x5689f0)},
        .contest = {var<Ptr<Recipe>>(0x57ca98), ptr<Ptr<Company>>(0x57ca9c), var<int32_t>(0x57cab4)},
        .contest_table = {var<Ptr<Recipe>>(0x57cc34), var<int32_t>(0x57cad8), var<int32_t>(0x568b48), ptr<int32_t>(0x57cadc)},
        .table = {var<Ptr<Recipe>>(0x57cda0), var<int32_t>(0x57cc3c), var<int32_t>(0x568bdc), ptr<int32_t>(0x57cc40)},
        .table_answer = var<Deletion>(0x57cc38),
        .pizza = {var<Ptr<Company>>(0x57cd98), var<int32_t>(0x57cd9c), var<uint8_t>(0x563870)},
    };
}

// ---- files of the user -----------------------------------------------------------------------------------------------------
// Texts for the original's C library lie in the scratch memory.
addr path(SavedKind kind, const std::string& file) {
    char* const to = &scratch<char>();
    std::snprintf(to, kScratchBytes / 2, kind == SavedKind::Recipe ? "save\\piz\\%s" : "save\\menu\\%s", file.c_str());
    return at(to);
}
std::string named(SavedKind kind, const char* name) { return std::string(name) + (kind == SavedKind::Recipe ? ".piz" : ".men"); }
class File {                                                // an ofstream or ifstream of the original
public:
    enum Mode : uint32_t { Read = 0xa1, Write = 0x82 };
    File(Mode mode, addr path) : stream_(call(0x54e221, {mode == Read ? 0x5cu : 0x58u})) { thiscall(mode == Read ? 0x54cc99 : 0x54d140, stream_, {path, mode, ref<uint32_t>(kShareMode), 1}); }
    ~File() { thiscall(ref<addr>(ref<addr>(ios())), ios(), {1}); }
    File(const File&) = delete;
    File& operator=(const File&) = delete;
    addr stream() const { return stream_; }
    bool failed() const { return ref<uint8_t>(ios() + 8) & 6; }
private:
    addr ios() const { return stream_ + ref<uint32_t>(ref<addr>(stream_) + 4); }
    addr stream_;
};

struct Ports final : BranchPorts {
    BranchViews& views() override { static BranchViews v = views_in_memory(); return v; }
    void at_end(gui::Window& w, PageEnd what) override {
        constexpr addr kEnds[] = {0x4900e0, 0x491990, 0x494970, 0x495f80, 0x498160, 0x4995b0, 0x49b4c0, 0x49d2b0, 0x49f200};
        thiscall(0x532310, at(&w), {kEnds[size_t(what)], 0});
    }

    void show_extension_price(gui::Window& w) override { call(0x48f710, {at(&w)}); }
    void show_employee(gui::Window& w, Company& c, int32_t restaurant, int32_t position) override { call(0x4b1a50, {at(&w), at(&c), uint32_t(restaurant), 0, uint32_t(position)}); }
    void show_plan(gui::Window& w, int32_t first, Company& c, int32_t restaurant, int32_t marked) override { call(0x4b1f40, {at(&w), uint32_t(first), at(&c), uint32_t(restaurant), uint32_t(marked)}); }
    void show_guests(gui::Window& w, int32_t id, int32_t company, const int32_t (&guests)[8][8]) override {
        std::memcpy(&scratch<uint8_t>(), guests, sizeof guests);
        thiscall(0x48a5a0, game_at(), {at(&w), uint32_t(id), uint32_t(company), at(&scratch<uint8_t>())});
    }
    void show_face(gui::Window& w, int32_t id, Employee& e) override { thiscall(0x54bb00, ref<addr>(kPortraits), {at(&w), uint32_t(id), at(&e)}); }
    uint32_t open_recipe_page() override { return thiscall(0x484c50, game_at()); }
    void mark_recipe_tab(gui::Window& tabs) override { call(0x4cfc80, {at(&tabs)}); }
    void drop_ingredient(bool in_contest, const Point& mouse) override { call(in_contest ? 0x49da50 : 0x499d20, {uint32_t(mouse.x), uint32_t(mouse.y)}); }
    void show_time(gui::Window& w) override { thiscall(0x488a10, game_at(), {at(&w)}); }
    void open_money(gui::Window& w, int32_t id, double amount) override {
        uint32_t words[2];
        std::memcpy(words, &amount, sizeof words);
        thiscall(0x54bcc0, money_display(), {at(&w), uint32_t(id)});
        thiscall(0x54bf50, money_display(), {words[0], words[1], 0});
    }
    void close_money() override { thiscall(0x54bcf0, money_display()); }
    void process_messages() override {
        thiscall(0x525a10, ref<addr>(kMenu), {0});
        game::wait_for_input(10);
    }
    bool program_ends() override { return gui::ports().is_ending(); }

    double flooring_price(int32_t style) override { return result(thiscall(0x48d020, game_at(), {uint32_t(style)})); }
    double wall_price(int32_t style) override { return result(thiscall(0x48d070, game_at(), {uint32_t(style)})); }
    Person* next_unemployed(Person& p) override { return ptr<Person>(thiscall(0x48a3b0, game_at(), {at(&p)})); }
    int32_t staff_problem(Person& p) override { return uint8_t(thiscall(0x50e550, at(&p))); }
    void sort_ingredients(int32_t* by_name, int32_t* unsorted) override { call(0x4a8030, {at(by_name), at(unsorted)}); }
    int32_t next_company(int32_t after) override { return int32_t(thiscall(0x486e60, game_at(), {uint32_t(after), 0})); }
    int32_t previous_company(int32_t before) override { return int32_t(thiscall(0x486ec0, game_at(), {uint32_t(before), 0})); }
    bool contest_is_open() override { return uint8_t(thiscall(0x48e060, game_at())); }

    int32_t recipes_on_menu(Company& c) override { return int32_t(thiscall(0x4ddde0, at(&c))); }
    Recipe* recipe_on_menu(Company& c, int32_t position) override { return ptr<Recipe>(thiscall(0x4dde30, at(&c), {uint32_t(position)})); }
    int32_t position_of_recipe(Company& c, Recipe* r) override { return int32_t(thiscall(0x4dde70, at(&c), {at(r)})); }
    int32_t menu_position_of(Company& c, Recipe* r) override { return int32_t(thiscall(0x4ddeb0, at(&c), {at(r)})); }
    double sales_share(Company& c, Recipe& r, int32_t restaurant) override { return result(thiscall(0x4ddf10, at(&c), {at(&r), uint32_t(restaurant)})); }
    void put_on_menu(Company& c, Recipe* r, bool on) override { thiscall(0x4e3460, at(&c), {at(r), on}); }
    void menu_changed(Company& c) override { thiscall(0x4ddd20, at(&c)); }
    void remove_recipe(Company& c, Recipe* r) override { thiscall(0x4ddd60, at(&c), {at(r)}); }
    bool is_special(Company& c, Recipe& r) override { return uint8_t(thiscall(0x4e0f40, at(&c), {at(&r)})); }
    int32_t average_rating(Company& c, int32_t group) override { return int32_t(thiscall(0x4e3f00, at(&c), {uint32_t(group)})); }
    int32_t use_of_capacity(Company& c, int32_t kind, int32_t slot, Restaurant* r) override { return int32_t(thiscall(0x4de600, at(&c), {uint32_t(kind), uint32_t(slot), at(r)})); }
    int32_t most_use_of_capacity(Company& c, Restaurant* r) override { return int32_t(thiscall(0x4de670, at(&c), {at(r)})); }
    int32_t restaurants_in(Company& c, int32_t city) override { return int32_t(thiscall(0x4de6c0, at(&c), {uint32_t(city)})); }
    bool pay(Company& c, Expense what, float amount, bool only_with_cover) override { return uint8_t(thiscall(0x4e0b60, at(&c), {uint32_t(what), bits(amount), only_with_cover, uint32_t(-1)})); }
    void earn(Company& c, int32_t kind, float amount) override { thiscall(0x4e0c40, at(&c), {uint32_t(kind), bits(amount), uint32_t(-1), 0}); }
    void hire(Company& c, int32_t person, Role role) override { thiscall(0x4e2080, at(&c), {uint32_t(person), uint32_t(role)}); }
    int32_t guard_trait(Company& c, int32_t trait) override { return int32_t(thiscall(0x4e25b0, at(&c), {0x17, uint32_t(trait)})); }
    AdCampaign* advertising_of(Company& c, int32_t restaurant) override { return ptr<AdCampaign>(thiscall(0x4e34a0, at(&c), {uint32_t(restaurant)})); }
    void stop_advertising(Company& c, AdCampaign& a) override { thiscall(0x4e3ab0, at(&c), {at(&a), 0}); }
    void start(AdCampaign& a, int32_t company) override { thiscall(0x50fb70, at(&a), {1, uint32_t(company)}); }
    int32_t strength(AdCampaign& a) override { return int32_t(thiscall(0x50f7f0, at(&a), {uint32_t(-1)})); }
    int32_t rating(AdCampaign& a, int32_t company, int32_t group) override { return int32_t(thiscall(0x50f870, at(&a), {uint32_t(company), uint32_t(group)})); }
    int32_t expected_effect(AdCampaign& a, int32_t company) override { return int32_t(thiscall(0x50fba0, at(&a), {uint32_t(company)})); }
    int32_t bar_length(int32_t rating) override { return int32_t(call(0x50fbe0, {uint32_t(rating)})); }
    void note(Missions& m, Task what) override { thiscall(0x503250, at(&m), {uint32_t(what), uint32_t(-1)}); }
    void check(Missions& m, Task what) override { thiscall(0x502f10, at(&m), {uint32_t(what), uint32_t(-1), uint32_t(-1)}); }

    std::vector<std::string> files(SavedKind kind) override {
        constexpr uint32_t kFound = kScratchBytes / 2, kName = 0x14;    // the answer of _findfirst()
        const addr found = at(&scratch<uint8_t>(kFound));
        std::vector<std::string> all;
        const uint32_t search = call(0x54f3d0, {path(kind, named(kind, "*")), found});
        if (search == uint32_t(-1)) return all;
        do all.emplace_back(ptr<char>(found + kName)); while (call(0x54f49d, {search, found}) != uint32_t(-1));
        call(0x54f565, {search});
        return all;
    }
    bool exists(SavedKind kind, const char* name) override {
        const addr file = path(kind, named(kind, name)), mode = at(&scratch<char>(kScratchBytes / 2));
        std::strcpy(ptr<char>(mode), "rb");
        const uint32_t opened = call(0x54dfe0, {file, mode});
        if (opened) call(0x54dee4, {opened});
        return opened;
    }
    bool write(SavedKind kind, const char* name, const std::function<void(Writer&)>& what) override {
        const File file(File::Write, path(kind, named(kind, name)));
        if (file.failed()) return false;
        FileWriter to(file.stream());
        what(to);
        return !file.failed();
    }
    bool read(SavedKind kind, const char* name, const std::function<bool(Reader&)>& what) override {
        const File file(File::Read, path(kind, name));
        if (file.failed()) return false;
        FileReader from(file.stream());
        return what(from) && !file.failed();
    }
    int32_t& file_version() override { return ref<int32_t>(kFileVersion); }
} g_ports;

void make_recipe_name(int32_t company, Recipe& recipe, const char* wish) { make_name_unique(company, recipe.name(), wish); }
template <void (*Fn)(Writer&)> Replacement saves(addr function, const char* name, std::array<uint8_t, 5> expected) {
    return {function, name, expected, [](Call& c) { FileWriter to(c.args[0]); Fn(to); }, 0, true};
}
template <void (*Fn)(Reader&)> Replacement loads(addr function, const char* name, std::array<uint8_t, 5> expected) {
    return {function, name, expected, [](Call& c) { FileReader from(c.args[0]); Fn(from); }, 0, true};
}

const std::vector<Replacement>& functions() {
    static const std::vector<Replacement> all{
        // What fills the pages
        plain<fill_branch_expansion>(0x48f860, "fill page branch expansion", {0x56, 0x57, 0x8b, 0x7c, 0x24}),
        plain<fill_branch_balance>(0x48fad0, "fill page branch balance", {0x55, 0x8b, 0xec, 0x83, 0xe4}),
        plain<fill_branch_furnishing>(0x490b00, "fill page branch furnishing", {0xa1, 0xe0, 0xc5, 0x57, 0x00}),
        plain<fill_branch_information>(0x491ea0, "fill page branch information", {0x56, 0x8b, 0x74, 0x24, 0x08}),
        plain<fill_branch_decorator>(0x492440, "fill page branch decorator", {0x56, 0x8b, 0x74, 0x24, 0x08}),
        plain<fill_branch_manager>(0x492b20, "fill page branch manager", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
        plain<fill_branch_staff>(0x493110, "fill page branch staff", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
        plain<fill_hire_staff>(0x4951f0, "fill page hire staff", {0x8b, 0x0d, 0x70, 0xc6, 0x57}),
        plain<fill_branch_menu>(0x4962e0, "fill page branch menu", {0x8a, 0x44, 0x24, 0x08, 0x83}),
        plain<fill_branch_advertising>(0x497180, "fill page branch advertising", {0x83, 0xec, 0x20, 0x53, 0x56}),
        plain<fill_recipe_book>(0x4983f0, "fill page recipe book", {0x53, 0x55, 0x56, 0x8b, 0x74}),
        plain<fill_create_recipe>(0x4999f0, "fill page create recipe", {0x53, 0x55, 0x56, 0x8b, 0x74}),
        plain<fill_automatic_recipes>(0x49af20, "fill page automatic recipes", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
        plain<fill_menu_card>(0x49bd90, "fill page menu card", {0x53, 0x55, 0x56, 0x8b, 0x74}),
        plain<fill_contest_task>(0x49cf90, "fill page contest task", {0xa1, 0xb4, 0xca, 0x57, 0x00}),
        plain<fill_create_contest_recipe>(0x49d770, "fill page create contest recipe", {0xa1, 0xe0, 0xc5, 0x57, 0x00}),
        plain<fill_recipe_ingredients>(0x49e270, "fill page recipe ingredients", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
        plain<fill_contest_ingredients>(0x49e940, "fill page contest ingredients", {0x8b, 0x0d, 0xa0, 0xcd, 0x57}),
        plain<fill_pizza_editor>(0x49f6e0, "fill page pizza editor", {0x56, 0x8b, 0x74, 0x24, 0x08}),
        // Their parts that others show too
        plain<draw_capacity>(0x4919f0, "draw use of capacity", {0x83, 0xec, 0x28, 0xa1, 0x70}),
        plain<sim::show_guests>(0x491c80, "show guests of a branch", {0x81, 0xec, 0x04, 0x01, 0x00}),
        plain<drop_ingredient_in_editor>(0x499d20, "drop ingredient on the pizza", {0x64, 0xa1, 0x00, 0x00, 0x00}),
        plain<drop_ingredient_in_contest>(0x49da50, "drop ingredient on the contest pizza", {0x64, 0xa1, 0x00, 0x00, 0x00}),
        plain<remove_toppings>(0x49d280, "remove pictures of the toppings", {0x56, 0x57, 0x8b, 0x7c, 0x24}),
        plain<forget_recipe>(0x49f190, "forget a recipe", {0x8b, 0x4c, 0x24, 0x04, 0xa1}),
        plain<make_recipe_name>(0x499f30, "make name of recipe unique", {0x81, 0xec, 0x04, 0x01, 0x00}),
        // The ends of the pages
        plain<end_branch_furnishing>(0x4900e0, "end branch furnishing", {0xa1, 0xe0, 0xc5, 0x57, 0x00}),
        plain<end_branch_information>(0x491990, "end branch information", {0xa1, 0xb0, 0xc6, 0x57, 0x00}),
        plain<end_hire_staff>(0x494970, "end hire staff", {0x56, 0xbe, 0xe0, 0xc6, 0x57}),
        plain<end_branch_menu>(0x495f80, "end branch menu", {0xa1, 0x14, 0xc7, 0x57, 0x00}),
        plain<end_recipe_book>(0x498160, "end recipe book", {0xa1, 0x08, 0xca, 0x57, 0x00}),
        plain<end_create_recipe>(0x4995b0, "end create recipe", {0x8b, 0x0d, 0xa0, 0xcd, 0x57}),
        plain<end_menu_card>(0x49b4c0, "end menu card", {0xa1, 0x94, 0xca, 0x57, 0x00}),
        plain<end_create_contest_recipe>(0x49d2b0, "end create contest recipe", {0x8b, 0x0d, 0xe0, 0xc5, 0x57}),
        plain<end_pizza_editor>(0x49f200, "end pizza editor", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
        // Saved games
        saves<save_furnishing_view>(0x4900c0, "save view of furnishing", {0x8b, 0x4c, 0x24, 0x04, 0x6a}),
        loads<load_furnishing_view>(0x4900a0, "load view of furnishing", {0x8b, 0x4c, 0x24, 0x04, 0x6a}),
        saves<save_information_view>(0x4919d0, "save view of information", {0x8b, 0x4c, 0x24, 0x04, 0x6a}),
        loads<load_information_view>(0x4919b0, "load view of information", {0x8b, 0x4c, 0x24, 0x04, 0x6a}),
        saves<save_decorator_view>(0x492250, "save view of decorator", {0x8b, 0x4c, 0x24, 0x04, 0x6a}),
        loads<load_decorator_view>(0x492230, "load view of decorator", {0x8b, 0x4c, 0x24, 0x04, 0x6a}),
        saves<save_recipe_book_view>(0x498130, "save view of recipe book", {0x56, 0x8b, 0x74, 0x24, 0x08}),
        loads<load_recipe_book_view>(0x498100, "load view of recipe book", {0x56, 0x8b, 0x74, 0x24, 0x08}),
        saves<save_create_recipe_view>(0x499590, "save view of create recipe", {0x8b, 0x4c, 0x24, 0x04, 0x6a}),
        loads<load_create_recipe_view>(0x499570, "load view of create recipe", {0x8b, 0x4c, 0x24, 0x04, 0x6a}),
        saves<save_automatic_recipes_view>(0x49ad00, "save view of automatic recipes", {0x56, 0x8b, 0x74, 0x24, 0x08}),
        loads<load_automatic_recipes_view>(0x49acd0, "load view of automatic recipes", {0x56, 0x8b, 0x74, 0x24, 0x08}),
        saves<save_menu_card_view>(0x49b490, "save view of menu card", {0x56, 0x8b, 0x74, 0x24, 0x08}),
        loads<load_menu_card_view>(0x49b460, "load view of menu card", {0x56, 0x8b, 0x74, 0x24, 0x08}),
        // What happens in the windows
        events<on_branch_expansion_event>(Window::BranchExpansion, "events of branch expansion", {0x8b, 0x44, 0x24, 0x0c, 0x56}),
        events<on_branch_balance_event>(Window::BranchBalance, "events of branch balance", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        events<on_branch_furnishing_event>(Window::BranchFurnishing, "events of branch furnishing", {0x64, 0xa1, 0x00, 0x00, 0x00}),
        events<on_branch_information_event>(Window::BranchInformation, "events of branch information", {0x8b, 0x44, 0x24, 0x0c, 0x83}),
        events<on_branch_decorator_event>(Window::BranchDecorator, "events of branch decorator", {0x64, 0xa1, 0x00, 0x00, 0x00}),
        events<on_branch_manager_event>(Window::BranchManager, "events of branch manager", {0x8b, 0x44, 0x24, 0x0c, 0x83}),
        events<on_branch_staff_event>(Window::BranchStaff, "events of branch staff", {0x8b, 0x44, 0x24, 0x0c, 0x81}),
        events<on_hire_staff_event>(Window::HireStaff, "events of hire staff", {0x64, 0xa1, 0x00, 0x00, 0x00}),
        events<on_branch_menu_event>(Window::BranchMenu, "events of branch menu", {0x8b, 0x44, 0x24, 0x0c, 0x83}),
        events<on_branch_advertising_event>(Window::BranchAdvertising, "events of branch advertising", {0x64, 0xa1, 0x00, 0x00, 0x00}),
        events<on_recipe_book_event>(Window::RecipeBook, "events of recipe book", {0x8b, 0x44, 0x24, 0x0c, 0x81}),
        events<on_create_recipe_event>(Window::CreateRecipe, "events of create recipe", {0x8b, 0x44, 0x24, 0x0c, 0x81}),
        events<on_automatic_recipes_event>(Window::AutomaticRecipes, "events of automatic recipes", {0x64, 0xa1, 0x00, 0x00, 0x00}),
        events<on_menu_card_event>(Window::MenuCard, "events of menu card", {0x8b, 0x44, 0x24, 0x0c, 0x56}),
        events<on_contest_task_event>(Window::ContestTask, "events of contest task", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        events<on_create_contest_recipe_event>(Window::CreateContestRecipe, "events of create contest recipe", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        events<on_recipe_ingredients_event>(Window::RecipeIngredients, "events of recipe ingredients", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        events<on_contest_ingredients_event>(Window::ContestIngredients, "events of contest ingredients", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        events<on_pizza_editor_event>(Window::PizzaEditor, "events of pizza editor", {0x53, 0x56, 0x8b, 0x74, 0x24}),
    };
    return all;
}
} // namespace

std::span<const Replacement> branch_view_functions() { return functions(); }
void connect_branch_views() { set_branch_ports(g_ports); }
void install_branch_views() { install(functions()); }
} // namespace pc2::port
