#include "installed.h"
#include "port/port.h"
#include "sim/company.h"
#include "sim/recipe.h"

using namespace pc2;
using namespace pc2::live;
namespace {
using guest::addr, guest::ptr, guest::ref, guest::thiscall, guest::to_guest, guest::call;
constexpr addr kNew = 0x54e221, kCreate = 0x50fc20, kInvent = 0x510c90, kRate = 0x512620, kDestroy = 0x510c10, kStreamWrite = 0x54cc2b, kStreamRead = 0x54cbc1;
constexpr uint32_t kRecipeBytes = 0x330;

std::vector<uint8_t> g_stream;
size_t g_read_at;
void stream_write(guest::Call& c) { const auto* p = ptr<uint8_t>(c.args[0]); g_stream.insert(g_stream.end(), p, p + c.args[1]); c.r.eax = c.r.ecx; }
void stream_read(guest::Call& c) { std::memcpy(ptr(c.args[0]), &g_stream.at(g_read_at), c.args[1]); g_read_at += c.args[1]; c.r.eax = c.r.ecx; }

class RecipeCompare : public Compare {
protected:
    std::vector<addr> recipes, restaurants;
    addr groups = 0;                                    // five selections of guest groups, eight bytes each
    void open(const char* save) {
        ASSERT_NO_FATAL_FAILURE(load(save));
        replace(kStreamWrite, stream_write, 8);
        replace(kStreamRead, stream_read, 8);
        for (int c = 0; c < sim::kCompanies; ++c) {
            sim::Company* const company = sim::game().company_or_none(c);
            if (!company) continue;
            for (int i = 0; i < company->recipes().count; ++i) recipes.push_back(company->recipes().find(i));
            for (int i = 0; i < company->restaurants().count; ++i) restaurants.push_back(company->restaurants().find(i));
        }
        ASSERT_FALSE(recipes.empty());
        groups = guest::alloc(5 * 8);
        for (int i = 0; i < 8; ++i) { ref<uint8_t>(groups + 8 + i) = 1; ref<uint8_t>(groups + 16 + i) = i == 2; ref<uint8_t>(groups + 24 + i) = i % 2; ref<uint8_t>(groups + 32 + i) = i > 4 ? 1 : 2; }
    }
    // No reference save has sold pizzas, so the original function books some: most recipes have sales, some have none.
    void add_sales() {
        seed(5);
        const addr order = guest::alloc(0x30);
        const auto random = [](uint32_t n) { return call(0x4034b0, {n}); };
        for (size_t i = 0; i < recipes.size(); ++i) for (uint32_t n = i % 4 == 3 ? 0 : 2 + random(50); n; --n) {
            ref<sim::Sale>(order + 0x14) = {int32_t(random(7)), float(random(3000)) / 7 - 40, float(random(9000)) / 13, int32_t(random(9)), int32_t(random(15)), int32_t(random(4)), int32_t(random(9))};
            thiscall(0x50ff80, recipes[i], {order, 0});
        }
    }
    static addr create(uint32_t with_toppings) { const addr r = call(kNew, {kRecipeBytes}); return thiscall(kCreate, r, {0, with_toppings}); }
};
// Lays the second half of the pieces opposite to the first, more or less.
void mirror(sim::List& toppings) {
    for (int i = 0, half = toppings.count / 2; i < half; ++i) {
        auto& a = *toppings.at<sim::Topping>(i); auto& b = *toppings.at<sim::Topping>(half + i);
        b.ingredient() = a.ingredient(); b.kind() = a.kind(); b.cut() = a.cut(); b.direction() = uint8_t((a.direction() + 3 + i % 3) % 8);
        auto& ingredient = *sim::game().ingredient(a.ingredient());
        const int w = ingredient.width(a.cut(), a.direction()) / 2, h = ingredient.height(a.cut(), a.direction()) / 2;
        b.left() = 2 * 266 - a.left() - 2 * w + i % 5; b.top() = 2 * 274 - a.top() - 2 * h - i % 7;
    }
}
} // namespace

TEST_F(RecipeCompare, Sales) {
    ASSERT_NO_FATAL_FAILURE(open("third-quarter.piz"));
    on_guest([&] {
        add_sales();
        const Installed native(port::install_recipes);
        const Comparison c = native.compare([&] {
            Hash h;
            for (const addr r : recipes) {
                h.add(thiscall(0x5102f0, r)); h.add(thiscall(0x510340, r)); h.add(thiscall(0x510580, r)); h.add(thiscall(0x50fe50, r));
                h.add(float_call(0x50fe70, r));
                for (int place = -1; place < 5; ++place) {
                    h.add(float_call(0x510390, r, {uint32_t(place)}));
                    for (int day = -1; day < 20; ++day) {
                        h.add(float_call(0x510030, r, {uint32_t(day), uint32_t(place)}));
                        for (int g = 0; g < 6; ++g) {
                            const addr selection = g == 5 ? 0 : groups + uint32_t(g) * 8;
                            h.add(float_call(0x5100b0, r, {uint32_t(day), selection, uint32_t(place)}));
                            h.add(thiscall(0x5101d0, r, {uint32_t(day), selection, uint32_t(place)}));
                        }
                    }
                }
                for (int g = 0; g < 6; ++g) {
                    const addr selection = g == 5 ? 0 : groups + uint32_t(g) * 8;
                    h.add(thiscall(0x510400, r, {selection})); h.add(float_call(0x510460, r, {selection}));
                    if (selection) h.add(float_call(0x5104f0, r, {selection}));
                }
                for (int g = -1; g < 9; ++g) { h.add(thiscall(0x513980, r, {uint32_t(g)})); h.add(thiscall(0x5104d0, r, {uint32_t(g)})); }
            }
            return h.value();
        });
        EXPECT_TRUE(c) << c;
        // Selling: the first sale of a recipe makes its list. Then everything goes away.
        const addr order = guest::alloc(0x30);
        for (int i = 0; i < 7; ++i) ref<uint32_t>(order + 0x14 + uint32_t(i) * 4) = i == 1 || i == 2 ? port::float_bits(1.5f + float(i)) : uint32_t(i + 2);
        const Comparison d = native.compare([&] {
            const addr fresh = create(1);
            for (int i = 0; i < 25; ++i) for (const addr r : {fresh, recipes[0]}) { ref<int32_t>(order + 0x24) = i / 3; thiscall(0x50ff80, r, {order, 0}); }
            Hash h;
            h.add(float_call(0x510390, fresh, {uint32_t(-1)}));
            thiscall(0x510600, recipes[0]);
            thiscall(0x5105c0, recipes[1]);
            thiscall(kDestroy, fresh);
            thiscall(kDestroy, recipes[2]);
            return h.value();
        });
        EXPECT_TRUE(d) << d;
        const Comparison nothing = compare([&] { thiscall(0x510600, recipes[0]); return 0u; }, [] { return 0u; });
        EXPECT_EQ(nothing.outcome, Comparison::Outcome::Different);
    });
}

TEST_F(RecipeCompare, SavedRecipes) {
    ASSERT_NO_FATAL_FAILURE(open("third-quarter.piz"));
    on_guest([&] {
        add_sales();
        const Installed native(port::install_recipes);
        for (const int version : {42, 46}) {
            ref<int32_t>(0x57c668) = version;
            const Comparison c = native.compare([&] {
                Hash h;
                for (const addr r : recipes) for (const uint32_t with_sales : {1u, 0u}) {
                    g_stream.clear();
                    thiscall(0x510640, r, {1, with_sales});
                    h.add_bytes(g_stream.data(), g_stream.size());
                    if (version == 42) g_stream.insert(g_stream.begin() + 0x40 + 4 + 4 + ref<sim::Recipe>(r).toppings().count * 21 + 0x158 + 0x1c + 4 + 1, 9);
                    h.add(uint32_t(g_stream.size()));
                    g_read_at = 0;
                    const addr copy = call(kNew, {kRecipeBytes});
                    thiscall(kCreate, copy, {1, 0});
                    h.add(uint32_t(g_read_at));
                }
                return h.value();
            });
            EXPECT_TRUE(c) << version << ": " << c;
        }
    });
}

TEST_F(RecipeCompare, Ratings) {
    ASSERT_NO_FATAL_FAILURE(open("third-quarter.piz"));
    on_guest([&] {
        const Installed native(port::install_recipes);
        const auto judge = [&](Hash& h, addr r) {
            for (int company = 0; company < 3; ++company) thiscall(kRate, r, {uint32_t(company)});
            h.add_bytes(ptr(r), 0x30c);
            for (const addr place : restaurants) {
                for (int g = -1; g < 9; ++g) for (const float price : {0.f, 0.8f, 4.5f, 7.25f, 12.f, 60.f}) {
                    h.add(thiscall(0x5139e0, r, {place, port::float_bits(price), uint32_t(g)}));
                    if (g >= 0) h.add(thiscall(0x513b00, r, {place, uint32_t(g), port::float_bits(price)}));
                }
                for (const int margin : {-999, 0, 100, 250}) {
                    h.add(float_call(0x513bf0, r, {place, uint32_t(margin)}));
                    const addr out = groups + 8; // four results
                    ref<int32_t>(out + 8) = margin;
                    thiscall(0x513c40, r, {place, out, out + 4, out + 8, out + 12});
                    h.add_bytes(ptr(out), 16);
                }
            }
        };
        const Comparison c = native.compare([&] { Hash h; for (const addr r : recipes) judge(h, r); return h.value(); });
        EXPECT_TRUE(c) << c;
        // Pizzas nobody would make: all cuts and directions, pieces at the edges of the picture and beyond, with and without bonus.
        for (uint32_t round = 0; round < 40; ++round) {
            const Comparison d = native.compare([&] {
                seed(round * 7919 + 1);
                Hash h;
                const auto random = [](uint32_t n) { return call(0x4034b0, {n}); };
                for (int company = 0; company < 1; ++company) { const addr f = ref<addr>(ref<addr>(to_guest(&sim::game()) + 0x224) + 0xa8); ref<int32_t>(f + 0xe8) = int(random(4)); ref<int32_t>(f + 0x1cc) = int(random(3)); }
                for (int i = 0; i < 6; ++i) {
                    const addr r = create(1);
                    auto& list = ref<sim::Recipe>(r).toppings();
                    const uint32_t kinds = 1 + random(12);
                    for (uint32_t n = 0, count = random(60); n < count; ++n) {
                        const addr t = thiscall(0x4d1b30, call(kNew, {0x1c}), {0});
                        auto& topping = ref<sim::Topping>(t);
                        topping.ingredient() = uint8_t(random(kinds) * 7 % 86);
                        topping.kind() = sim::game().ingredient(topping.ingredient())->kind();
                        topping.cut() = uint8_t(random(4));
                        topping.direction() = uint8_t(random(8));
                        const bool odd = random(12) == 0;
                        topping.left() = int32_t(odd ? random(900) : 40 + random(420)) - (odd ? 60 : 0);
                        topping.top() = int32_t(odd ? random(720) : 40 + random(420)) - (odd ? 60 : 0);
                        topping.removed() = random(9) == 0;
                        thiscall(0x4014b0, to_guest(&list), {t});
                    }
                    for (int n = 0; n < 7; ++n) list.at<sim::Topping>(n)->direction() = uint8_t(random(8)); // a random recipe has none
                    mirror(list);
                    judge(h, r);
                    thiscall(0x513a90, r, {0});
                }
                return h.value();
            });
            ASSERT_TRUE(d) << round << ": " << d;
        }
        // The inputs have to reach the interesting cases: opposite pieces, directions, and a copy of another recipe.
        const addr r = create(1), copy = create(0);
        auto& list = ref<sim::Recipe>(r).toppings();
        for (int n = 0; n < 7; ++n) { auto& t = *list.at<sim::Topping>(n); t.direction() = 1; t.cut() = 3; t.ingredient() = 9; t.left() = 200 + n; t.top() = 200; }
        mirror(list);
        for (int n = 0; n < 7; ++n) { auto& t = ref<sim::Topping>(call(kNew, {0x1c})); std::memcpy(ptr(to_guest(&t)), list.at<sim::Topping>(n), 0x1c); ref<sim::Recipe>(copy).toppings().add(&t); }
        sim::game().company(0)->recipes().add(ptr(copy));
        for (const addr x : {copy, r, r}) thiscall(kRate, x, {0});
        EXPECT_GE(ref<sim::Recipe>(r).pairs(), 3);
        EXPECT_GE(ref<sim::Recipe>(r).directed_pairs(), 3);
        EXPECT_EQ(ref<sim::Recipe>(r).is_original(), 0);
    });
}

TEST_F(RecipeCompare, InventedRecipes) {
    ASSERT_NO_FATAL_FAILURE(open("own-recipe.piz"));
    on_guest([&] {
        const Installed native(port::install_recipes);
        std::vector<uint32_t> kinds(sim::kIngredientKinds);
        for (int i = 0; i < sim::kIngredients; ++i) { const uint32_t k = sim::game().ingredient(i)->kind(); ASSERT_LT(k, kinds.size()); ++kinds[k]; if (i % 8 == 0 || i == 85) std::printf("%d:%u ", i, k); }
        std::printf("\n");
        const uint32_t city = uint32_t(sim::game().current_city());
        for (uint32_t group = 0; group < 8; ++group) for (uint32_t precision = 0; precision < 3; ++precision) {
            const Comparison c = native.compare([&] {
                Hash h;
                for (uint32_t s = 0; s < 12; ++s) {
                    seed(s * 104729 + group * 31 + precision);
                    const addr r = call(kNew, {kRecipeBytes});
                    thiscall(kInvent, r, {s % 2, group, precision, city, uint32_t(-1)});
                    h.add_bytes(ptr(r), 0x30c);
                    h.add(uint32_t(ref<sim::Recipe>(r).toppings().count));
                }
                return h.value();
            }, {.ignore = {}, .timeout_ms = 60'000});
            ASSERT_TRUE(c) << group << " " << precision << ": " << c;
        }
        for (uint32_t famous = 1; famous <= 3; ++famous) {
            const Comparison c = native.compare([&] {
                for (uint32_t s = 0; s < 12; ++s) { seed(s * 7 + 3); thiscall(kInvent, call(kNew, {kRecipeBytes}), {0, s % 8, s % 3, city, famous}); }
                return 0u;
            });
            ASSERT_TRUE(c) << famous << ": " << c;
        }
    });
}
