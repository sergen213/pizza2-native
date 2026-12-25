#pragma once
#include "sim/game.h"
#include "sim/ingredient.h"
#include "sim/stream.h"

namespace pc2::sim {
struct City;
struct Restaurant;
constexpr int32_t kAll = -1;                            // for days, restaurants, groups and the like
constexpr int32_t kGuestGroups = 8;
namespace guest_group { enum : int32_t { Kids, Teens, Students, Louts, Yuppies, BigShots, Gothics, Tourists, Celebrities }; }

// One piece of an ingredient on a pizza.
struct Topping : Object {
    static constexpr uint32_t kSize = 0x1c;
    uint8_t& ingredient() { return field<uint8_t>(0x04); }
    uint8_t& kind() { return field<uint8_t>(0x05); }
    uint8_t& cut() { return field<uint8_t>(0x06); }
    int32_t& left() { return field<int32_t>(0x08); }                            // on the picture of the pizza
    int32_t& top() { return field<int32_t>(0x0c); }
    uint8_t& direction() { return field<uint8_t>(0x10); }
    uint8_t& removed() { return field<uint8_t>(0x11); }
    int32_t& x() { return field<int32_t>(0x14); }                               // centre
    int32_t& y() { return field<int32_t>(0x18); }

    void create();
    void save(Writer&);
    void load(Reader&);
};

struct Sale {
    int32_t count;
    float profit, revenue;
    int32_t wanted, day, restaurant, group;
};
static_assert(sizeof(Sale) == 0x1c);

struct Recipe : Object {
    static constexpr uint32_t kBytes = 0x330;
    static constexpr int32_t kSectors = 24, kMostNameBytes = 64;
    char* name() { return &field<char>(0x04); }
    float& cost() { return field<float>(0x44); }                                // of the ingredients
    List& toppings() { return field<List>(0x48); }
    int32_t& amount(int32_t ingredient) { return field<int32_t>(0x64 + size_t(ingredient) * 4); }   // grams
    int32_t& share(int32_t kind) { return field<int32_t>(0x1bc + size_t(kind) * 4); }               // percent of the weight
    int32_t& weight() { return field<int32_t>(0x1d8); }
    uint8_t& on_menu() { return field<uint8_t>(0x1dc); }
    uint8_t& flag_1dd() { return field<uint8_t>(0x1dd); }
    int32_t& coverage(int32_t sector) { return field<int32_t>(0x1e0 + size_t(sector) * 4); }        // covered pixels
    int32_t& is_original() { return field<int32_t>(0x240); }                    // no company has a similar recipe
    int32_t& evenness() { return field<int32_t>(0x244); }
    int32_t& symmetry() { return field<int32_t>(0x248); }
    int32_t& cut_look() { return field<int32_t>(0x24c); }
    int32_t& thrill() { return field<int32_t>(0x250); }
    int32_t& refinement() { return field<int32_t>(0x254); }
    int32_t& alignment() { return field<int32_t>(0x258); }                      // of the directions of opposite pieces
    int32_t& pairs() { return field<int32_t>(0x25c); }
    int32_t& directed_pairs() { return field<int32_t>(0x260); }
    int32_t& look(int32_t group) { return field<int32_t>(0x264 + size_t(group) * 4); }
    int32_t& taste(int32_t group) { return field<int32_t>(0x284 + size_t(group) * 4); }
    int32_t& harmony(int32_t group) { return field<int32_t>(0x2a4 + size_t(group) * 4); }
    int32_t& rating(int32_t group) { return field<int32_t>(0x2c4 + size_t(group) * 4); }
    int32_t& price_effect(int32_t group) { return field<int32_t>(0x2e4 + size_t(group) * 4); }
    Ptr<List>& sales() { return field<Ptr<List>>(0x304); }                      // of Sale; none before the first
    int32_t& target_group() { return field<int32_t>(0x308); }
    int32_t& recently_sold() { return field<int32_t>(0x30c); }
    uint32_t& placement_file() { return field<uint32_t>(0x310); }
    float& planned(int32_t kind) { return field<float>(0x314 + size_t(kind) * 4); } // grams still to place while a recipe is invented

    // ---- sales. groups: eight bytes, 1 selects a group, or nullptr for all
    void add_sale(const Sale&);
    double revenue(int32_t day, int32_t restaurant);
    double profit(int32_t day, const uint8_t* groups, int32_t restaurant);
    int32_t sold(int32_t day, const uint8_t* groups, int32_t restaurant);
    int32_t first_day();
    int32_t last_day();
    double best_daily_revenue(int32_t restaurant);
    double best_daily_profit(const uint8_t* groups);
    int32_t most_sold_on_a_day(const uint8_t* groups);

    // ---- ratings, 0..100
    int32_t rating_of(int32_t group);                   // kAll: average; celebrities judge like big shots
    double average_rating(const uint8_t* groups);
    int32_t rating_at_price(Restaurant& restaurant, float price, int32_t group);
    int32_t rating_in_city(Restaurant& restaurant, int32_t group, float price);
    void rate(int32_t company);                         // computes everything from the toppings

    // ---- content
    int32_t visible_toppings();
    int32_t used_ingredients();
    double ingredient_cost();
    void sum_up();                                      // amounts, shares and weight
    void clear_ratings();
    bool contains(int32_t ingredient) { return amount(ingredient) > 0; }

    // Price on the menu: a restaurant adds a fixed amount and a percentage. kOwnMargin: the one of the restaurant.
    static constexpr int32_t kOwnMargin = -999;
    double menu_price(Restaurant& restaurant, int32_t margin_percent);
    struct PriceParts { int32_t margin_percent, margin_fixed, level_percent; float cost; };
    PriceParts price_parts(Restaurant& restaurant, int32_t margin_percent);

    // ---- life
    void create(bool with_toppings);                    // for the editor: empty, or seven random pieces
    // An invented recipe for a group of guests. precision 0, 1 or 2; famous: one of the pizzas everybody knows.
    enum Famous : int32_t { Unknown = -1, Margherita = 1, Salami, Ham };
    void invent(int32_t company, int32_t group, int32_t precision, int32_t city, int32_t famous);
    void name_after_main_ingredient(int32_t company);
    void clear_toppings();
    void clear_sales();                                 // leaves the empty list
    void destroy();
    void save(Writer&, bool with_sales);
    void load(Reader&, int32_t version);

private:
    void start_empty();
    float place(int32_t ring, Ingredient&, int32_t place, int32_t cut, int32_t count);  // returns the grams
    void place_kind(City&, int32_t group, int32_t slack, uint32_t most_ingredients, uint8_t kind, int32_t famous);
    void locate(Topping&);
    void cover(Topping&);
    void rate_originality();
    void rate_evenness();
    void rate_symmetry();
    void rate_pair(Topping&, Topping&);
    void average_properties();
    void rate_look();
    void rate_taste();
    void rate_harmony();
    void rate_total(int32_t company);
    void compute_price_effect(Restaurant& restaurant, float price);
};

enum class RecipeText { NoName, Pizza, Margherita, Salami, Ham };

// What recipes need from parts that are still original code.
class RecipePorts {
public:
    virtual const char* text(RecipeText) = 0;
    virtual const char* group_name(int32_t group) = 0;
    virtual void set_unique_name(Recipe&, int32_t company, const char* wish) = 0;   // adds a number when the name is taken
    virtual int32_t best_cut(Ingredient&) = 0;
    virtual int32_t random_cut(Ingredient&) = 0;
    virtual List* ingredients_of(uint8_t kind) = 0;                                 // a new list
    // How much a group of guests in this city likes an ingredient. popularity and favourite are parts of the result.
    virtual int32_t preference(City&, bool with_price, int32_t group, Ingredient&, int32_t& popularity, int32_t& favourite) = 0;
    virtual float expected_price(City&, int32_t group) = 0;
    virtual double price_level(Restaurant& restaurant) = 0;                             // of the ingredients it buys
    virtual int32_t player_company() = 0;
    virtual uint32_t open_placements() = 0;                                         // daten/ingredients.tab
    virtual void read_placement(uint32_t file, int32_t index, int16_t& x, int16_t& y) = 0;
    virtual void close_placements(uint32_t file) = 0;
    virtual const int32_t* circle() = 0;                                            // half chords of a circle with radius 2048
protected:
    ~RecipePorts() = default;
};
void set_recipe_ports(RecipePorts&);
RecipePorts& recipe_ports();
} // namespace pc2::sim
