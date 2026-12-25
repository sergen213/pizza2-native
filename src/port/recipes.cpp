// Recipes: ingredients on a pizza, ratings, sales.
#include "sim/archives.h"
#include "sim/recipe.h"
#include "port/guest_io.h"
#include "port/internal.h"
#include "port/port.h"
#include "port/recipes.h"
#include "sim/host.h"

namespace pc2::port {
using namespace guest;
namespace {
constexpr addr kSaveVersion = 0x57c668, kArchives = 0x57c5d8, kIsoEngine = 0x57c5cc, kCircle = 0x2c4f4, kPlacementFile = 0x573ae0;
constexpr addr kNoName = 0x582c6c, kPizza = 0x5827a0, kMargherita = 0x582788, kSalami = 0x5828ec, kHam = 0x58207c, kGroupNames = 0x5834d4; // char*
constexpr uint32_t kOrderSale = 0x14;           // the sale inside a guest's order
// original code
constexpr addr kUniqueName = 0x499f30, kBestCut = 0x4e47e0, kRandomCut = 0x4e4810, kIngredientsOfKind = 0x488b30, kPreference = 0x4d7640,
               kExpectedPrice = 0x489070, kPriceLevel = 0x47fd90, kPlayerCompany = 0x482820, kOpen = 0x402290, kRead = 0x402750, kClose = 0x402990;

struct Ports final : sim::RecipePorts {
    static addr game() { return to_guest(&sim::game()); }
    const char* text(sim::RecipeText t) override {
        switch (t) {
        case sim::RecipeText::NoName: return ptr<char>(ref<addr>(kNoName));
        case sim::RecipeText::Pizza: return ptr<char>(ref<addr>(kPizza));
        case sim::RecipeText::Margherita: return ptr<char>(ref<addr>(kMargherita));
        case sim::RecipeText::Salami: return ptr<char>(ref<addr>(kSalami));
        case sim::RecipeText::Ham: return ptr<char>(ref<addr>(kHam));
        }
        return "";
    }
    const char* group_name(int32_t group) override { return ptr<char>(ref<addr>(kGroupNames + uint32_t(group) * 4)); }
    void set_unique_name(sim::Recipe& r, int32_t company, const char* wish) override {
        char* const text = &scratch<char>();
        std::strcpy(text, wish);
        call(kUniqueName, {uint32_t(company), to_guest(&r), to_guest(text)});
    }
    int32_t best_cut(sim::Ingredient& i) override { return uint8_t(thiscall(kBestCut, to_guest(&i))); }
    int32_t random_cut(sim::Ingredient& i) override { return uint8_t(thiscall(kRandomCut, to_guest(&i))); }
    sim::List* ingredients_of(uint8_t kind) override { return ptr<sim::List>(thiscall(kIngredientsOfKind, game(), {kind})); }
    int32_t preference(sim::City& city, bool with_price, int32_t group, sim::Ingredient& i, int32_t& popularity, int32_t& favourite) override {
        int32_t* const out = &scratch<int32_t>();
        const auto liked = int32_t(thiscall(kPreference, to_guest(&city), {with_price, uint32_t(group), to_guest(&i), to_guest(out), to_guest(out + 1)}));
        popularity = out[0];
        favourite = out[1];
        return liked;
    }
    float expected_price(sim::City& city, int32_t group) override {
        thiscall(kExpectedPrice, game(), {to_guest(&city), uint32_t(group)});
        return float(take_float());
    }
    double price_level(sim::Restaurant& r) override { thiscall(kPriceLevel, to_guest(&r)); return take_float(); }
    int32_t player_company() override { return int32_t(thiscall(kPlayerCompany, game())); }
    uint32_t open_placements() override { return thiscall(kOpen, ref<addr>(kArchives), {kPlacementFile, 0}); }
    void read_placement(uint32_t file, int32_t index, int16_t& x, int16_t& y) override {
        int16_t* const at = &scratch<int16_t>();
        ref<sim::OpenFile>(file).seek(index * 4, sim::OpenFile::From::Begin);
        for (int i = 0; i < 2; ++i) thiscall(kRead, ref<addr>(kArchives), {to_guest(at + i), 2, file});
        x = at[0];
        y = at[1];
    }
    void close_placements(uint32_t file) override { thiscall(kClose, ref<addr>(kArchives), {file}); }
    const int32_t* circle() override { return ptr<int32_t>(ref<addr>(kIsoEngine) + kCircle); }
} g_ports;

sim::Recipe& recipe(const Call& c) { return ref<sim::Recipe>(c.r.ecx); }
sim::Topping& topping(const Call& c) { return ref<sim::Topping>(c.r.ecx); }
void load_topping(Call& c) { FileReader r(c.args[0]); topping(c).load(r); }
void save_topping(Call& c) { FileWriter w(c.args[0]); topping(c).save(w); }
void create_topping(Call& c) {
    if (c.args[0]) { ref<addr>(c.r.ecx) = sim::host().vtable(sim::Class::Topping); load_topping(c); }
    else topping(c).create();
    c.r.eax = c.r.ecx;
}
void load(sim::Recipe& r, addr stream) { FileReader reader(stream); r.load(reader, ref<int32_t>(kSaveVersion)); }
void create(Call& c) {
    sim::Recipe& r = recipe(c);
    if (const addr stream = c.args[0]) {
        r.toppings().create(0);
        r.vtable() = sim::host().vtable(sim::Class::Recipe);
        load(r, stream);
    } else r.create(c.args[1] & 0xff);
    c.r.eax = c.r.ecx;
}
void invent(Call& c) {
    recipe(c).invent(int32_t(c.args[0]), int32_t(c.args[1]), int32_t(c.args[2]), int32_t(c.args[3]), int32_t(c.args[4]));
    c.r.eax = c.r.ecx;
}
void rating(Call& c) { c.r.eax = uint32_t(recipe(c).rating_of(int32_t(c.args[0]))); }
void price_parts(Call& c) {
    int32_t& margin = ref<int32_t>(c.args[3]);
    const auto parts = recipe(c).price_parts(ref<sim::Restaurant>(c.args[0]), margin);
    margin = parts.margin_percent;
    ref<int32_t>(c.args[1]) = parts.margin_fixed;
    ref<float>(c.args[2]) = parts.cost;
    ref<int32_t>(c.args[4]) = parts.level_percent;
}
} // namespace

void install_recipes() {
    sim::set_recipe_ports(g_ports);
    set_employee_ports();
    install(employee_functions());
    set_building_ports();
    install(building_functions());
    set_city_ports();
    install(city_functions());
    set_system_ports();
    install(system_functions());
    replace(0x4d1b30, "create topping", {0x8b, 0x44, 0x24, 0x04, 0x56}, create_topping, 4);
    replace(0x4d1ba0, "save topping", {0x56, 0x8b, 0xf1, 0x57, 0x8b}, save_topping, 4);
    replace(0x4d1c20, "load topping", {0x56, 0x8b, 0xf1, 0x57, 0x8b}, load_topping, 4);
    replace(0x50fc20, "create recipe", {0x6a, 0xff, 0x68, 0x06, 0xa4}, create, 8);
    replace(0x50fe50, "ingredients of recipe", {0x33, 0xc0, 0x83, 0xc1, 0x64}, [](Call& c) { c.r.eax = uint32_t(recipe(c).used_ingredients()); }, 0);
    replace(0x50fe70, "cost of recipe", {0x51, 0xd9, 0x05, 0xe4, 0xc2}, [](Call& c) { give_float(recipe(c).ingredient_cost()); }, 0);
    replace(0x50fec0, "sum up recipe", {0x53, 0x55, 0x56, 0x8b, 0xf1}, [](Call& c) { recipe(c).sum_up(); }, 0);
    replace(0x50ff80, "sale of recipe", {0x6a, 0xff, 0x68, 0x1b, 0xa4}, [](Call& c) { recipe(c).add_sale(ref<sim::Sale>(c.args[0] + kOrderSale)); }, 8);
    replace(0x510030, "revenue of recipe", {0x51, 0x53, 0x8b, 0xd9, 0xc7}, [](Call& c) { give_float(recipe(c).revenue(int32_t(c.args[0]), int32_t(c.args[1]))); }, 8);
    replace(0x5100b0, "profit of recipe", {0x83, 0xec, 0x2c, 0x8b, 0x81}, [](Call& c) { give_float(recipe(c).profit(int32_t(c.args[0]), ptr<uint8_t>(c.args[1]), int32_t(c.args[2]))); }, 12);
    replace(0x5101d0, "pizzas sold", {0x83, 0xec, 0x2c, 0x8b, 0x81}, [](Call& c) { c.r.eax = uint32_t(recipe(c).sold(int32_t(c.args[0]), ptr<uint8_t>(c.args[1]), int32_t(c.args[2]))); }, 12);
    replace(0x5102f0, "first sale", {0x53, 0x8b, 0xd9, 0x57, 0xbf}, [](Call& c) { c.r.eax = uint32_t(recipe(c).first_day()); }, 0);
    replace(0x510340, "last sale", {0x53, 0x8b, 0xd9, 0x57, 0x83}, [](Call& c) { c.r.eax = uint32_t(recipe(c).last_day()); }, 0);
    replace(0x510390, "best revenue", {0x51, 0x57, 0x8b, 0xf9, 0xc7}, [](Call& c) { give_float(recipe(c).best_daily_revenue(int32_t(c.args[0]))); }, 4);
    replace(0x510400, "most pizzas sold", {0x51, 0x53, 0x57, 0x8b, 0xf9}, [](Call& c) { c.r.eax = uint32_t(recipe(c).most_sold_on_a_day(ptr<uint8_t>(c.args[0]))); }, 4);
    replace(0x510460, "best profit", {0x51, 0x57, 0x8b, 0xf9, 0xc7}, [](Call& c) { give_float(recipe(c).best_daily_profit(ptr<uint8_t>(c.args[0]))); }, 4);
    replace(0x5104d0, "rating of recipe", {0x8b, 0x44, 0x24, 0x04, 0x83}, rating, 4);
    replace(0x5104f0, "average rating", {0x83, 0xec, 0x28, 0x53, 0x55}, [](Call& c) { give_float(recipe(c).average_rating(ptr<uint8_t>(c.args[0]))); }, 4);
    replace(0x510580, "visible toppings", {0x55, 0x56, 0x57, 0x8b, 0xf9}, [](Call& c) { c.r.eax = uint32_t(recipe(c).visible_toppings()); }, 0);
    replace(0x5105c0, "clear toppings", {0x53, 0x55, 0x8b, 0xe9, 0x56}, [](Call& c) { recipe(c).clear_toppings(); }, 0);
    replace(0x510600, "clear sales", {0x57, 0x8b, 0xf9, 0x8b, 0x87}, [](Call& c) { recipe(c).clear_sales(); }, 0);
    replace(0x510640, "save recipe", {0x51, 0x55, 0x56, 0x8b, 0x74}, [](Call& c) { FileWriter w(c.args[0]); recipe(c).save(w, c.args[1] & 0xff); }, 8);
    replace(0x5108e0, "load recipe", {0x64, 0xa1, 0x00, 0x00, 0x00}, [](Call& c) { load(recipe(c), c.args[0]); }, 4);
    replace(0x510c10, "destroy recipe", {0x6a, 0xff, 0x68, 0x5b, 0xa4}, [](Call& c) { recipe(c).destroy(); }, 0);
    replace(0x510c90, "invent recipe", {0x6a, 0xff, 0x68, 0x7b, 0xa4}, invent, 20);
    replace(0x512620, "rate recipe", {0x56, 0x8b, 0xf1, 0x57, 0xb9}, [](Call& c) { recipe(c).rate(int32_t(c.args[0])); }, 4);
    replace(0x513980, "rating of recipe", {0x8b, 0x54, 0x24, 0x04, 0x33}, rating, 4);
    replace(0x5139e0, "rating at price", {0x51, 0x53, 0x56, 0x8b, 0x74}, [](Call& c) { c.r.eax = uint32_t(recipe(c).rating_at_price(ref<sim::Restaurant>(c.args[0]), std::bit_cast<float>(c.args[1]), int32_t(c.args[2]))); }, 12);
    replace(0x513a90, "name recipe", {0x83, 0xec, 0x50, 0x53, 0x8b}, [](Call& c) { recipe(c).name_after_main_ingredient(int32_t(c.args[0])); }, 4);
    replace(0x513b00, "rating in city", {0x83, 0xec, 0x0c, 0x53, 0x55}, [](Call& c) { c.r.eax = uint32_t(recipe(c).rating_in_city(ref<sim::Restaurant>(c.args[0]), int32_t(c.args[1]), std::bit_cast<float>(c.args[2]))); }, 12);
    replace(0x513bf0, "menu price", {0x8b, 0x44, 0x24, 0x08, 0x56}, [](Call& c) { give_float(recipe(c).menu_price(ref<sim::Restaurant>(c.args[0]), int32_t(c.args[1]))); }, 8);
    replace(0x513c40, "parts of the price", {0x8b, 0x44, 0x24, 0x10, 0x56}, price_parts, 20);
}
} // namespace pc2::port
