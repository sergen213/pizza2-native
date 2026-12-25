#pragma once
#include "sim/object.h"

namespace pc2::sim {
// Where a restaurant's money comes from and goes to. The first incomes are guest types 0..7; 0..19 count as sales.
enum class Income : int32_t { Furniture = 0x15, Other = 0x17, ProtectionMoney = 0x19 };
enum class Expense : int32_t {
    Building = 2, Headquarters = 3, MayorDonation = 0x14, Crime = 0x17,
    Rent = 1, Furniture = 4, Repairs = 5, Cooks = 6, Waiters = 7, Managers = 8, Ingredients = 12, Helpers = 13, FreeMeals = 0x12, Purchasing = 0x13,
};
constexpr int kIncomes = 26, kSales = 20, kExpenses = 25;

// One day of a restaurant's books.
struct Account : Object {
    static constexpr uint32_t kBytes = 0x35c;
    int32_t& day() { return field<int32_t>(0x04); }
    int32_t& year() { return field<int32_t>(0x08); }
    float* income() { return &field<float>(0x10); }     // [kIncomes]
    float* expenses() { return &field<float>(0x78); }   // [kExpenses]
};
} // namespace pc2::sim
