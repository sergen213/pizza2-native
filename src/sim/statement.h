#pragma once
#include <array>
#include <cstdint>
#include <span>
#include "sim/stream.h"

namespace pc2::sim {
struct Company;
constexpr int32_t kAny = -1;                    // for a category, year or quarter: all of them
constexpr int32_t kWholeYear = -2;              // the quarter of a statement that covers a year

// Income categories 0..19 are the 20 dishes of a restaurant, and in a company's statement its 20 restaurants.
constexpr int32_t kSalesCategories = 20, kIncomeCategories = 26, kExpenseCategories = 25;
enum class Income : int32_t { FormerRestaurants = 20, ProtectionMoney = 25 };     // only those that are used here
enum class Expense : int32_t {
    Headquarters = 3, Guards = 10, SoldStock = 12, CompanyAdvertising = 15, RestaurantAdvertising = 16, PosterAdvertising = 17, Interest = 22, Crime = 23
};

// The money of one quarter, or of one year, of a restaurant or a company. Same layout as the original's object.
struct Statement {
    static constexpr size_t kNames = 20, kNameBytes = 32;
    uint32_t vtable;
    int32_t quarter;                            // since the start of the game, or kWholeYear
    int32_t year;
    int32_t restaurants;                        // when the statement was opened; -1 for one of a restaurant
    std::array<float, kIncomeCategories> income;
    std::array<float, kExpenseCategories> expenses;
    char names[kNames][kNameBytes];             // of the 20 sales categories

    Statement* create(int32_t quarter, int32_t year, Company*);
    Statement* create_for_restaurant(int32_t quarter, int32_t year);
    Statement* load(Reader&);
    void read(Reader&);
    void write(Writer&) const;
    double total_income();
    double total_expenses();
    // Is it one of those that kAny stands for? Year totals only count when they are asked for.
    bool matches(int32_t in_year, int32_t in_quarter) const;
};
static_assert(sizeof(Statement) == 0x35c);
// sum plus the wanted category, or all of them. Not rounded: the original stores a float but may return this.
double add_categories(float sum, std::span<const float> categories, int32_t category);
} // namespace pc2::sim
