#pragma once
#include <span>
#include "sim/object.h"
#include "sim/stream.h"

namespace pc2::sim {
struct Company;
// Where the money of a restaurant or a company comes from and goes to. The first 20 incomes count as sales: 0..7 are the guest types
// of a restaurant; in a company's books they are its restaurants.
enum class Income : int32_t { FormerRestaurants = 20, Furniture = 21, Deliveries = 22, Other = 23, ContestPrize = 24, MissionReward = 24,
    ProtectionMoney = 25 };
enum class Expense : int32_t {
    WarehouseRent = 0, Rent = 1, Building = 2, Headquarters = 3, Furniture = 4, Repairs = 5, Cooks = 6, Waiters = 7, Managers = 8, Planning = 9, Guards = 10,
    Training = 11, Ingredients = 12, Helpers = 13, Deliveries = 14, CompanyAdvertising = 15, RestaurantAdvertising = 16, PosterAdvertising = 17, FreeMeals = 18,
    Purchasing = 19, MayorDonation = 20, PoliceDonation = 21, Interest = 22, Crime = 23, MissionPenalty = 24,
};
constexpr int kIncomes = 26, kSales = 20, kExpenses = 25;

// The books of one day, which is a quarter of the calendar, or of a whole year.
struct Account : Object {
    static constexpr uint32_t kBytes = 0x35c;
    static constexpr int32_t kWholeYear = -2;               // the day of an account that covers a year
    static constexpr int kNames = 20, kNameBytes = 32;
    int32_t& day() { return field<int32_t>(0x04); }
    int32_t& year() { return field<int32_t>(0x08); }
    int32_t& restaurants() { return field<int32_t>(0x0c); } // when the account was opened; -1 for one of a restaurant
    float* income() { return &field<float>(0x10); }         // [kIncomes]
    float* expenses() { return &field<float>(0x78); }       // [kExpenses]
    char* name(int i) { return &field<char>(size_t(0xdc + i * kNameBytes)); }   // of a restaurant

    Account* create_for(int32_t day, int32_t year, Company*);
    Account* create(int32_t day, int32_t year);             // for a restaurant
    Account* load(Reader&);                                 // into new memory
    void read(Reader&);
    void save(Writer&);
    double total_income();
    double total_expenses();
    // Is it one of those that kAll stands for? Accounts of a year only count when they are asked for.
    bool matches(int32_t in_year, int32_t on_day);
};
Account* new_account(int32_t day, int32_t year);            // for a restaurant
// sum plus the wanted kind, or all of them. Not rounded: the original stores a float but may return this.
double add_kinds(float sum, std::span<const float> kinds, int32_t kind);
} // namespace pc2::sim
