#pragma once
#include "sim/list.h"

namespace pc2::sim {
struct Building;
struct Supplier {                                                       // of ingredients
    int32_t unknown[2];
    float rise_per_warehouse;                                           // of the price
    float price;                                                        // factor
    int32_t unknown_too[20];
};
static_assert(sizeof(Supplier) == 0x60);
struct City : Object {
    static constexpr int kSuppliers = 5;
    float& price_level() { return field<float>(0x94); }
    int32_t& number() { return field<int32_t>(0xc1c); }
    int32_t* headquarters_level() { return &field<int32_t>(0xc20); }    // these four by company number
    int32_t* police_donations() { return &field<int32_t>(0xcb0); }
    int32_t* attraction() { return &field<int32_t>(0xd40); }            // percent, of the company's restaurants
    int32_t* donations_to_mayor() { return &field<int32_t>(0xdac); }
    Supplier* suppliers() { return &field<Supplier>(0xdc8); }
    Ptr<Object>& map() { return field<Ptr<Object>>(0xfa8); }
    List& buildings() { return field<List>(0xfac); }
    int32_t& contest_group() { return field<int32_t>(0x1148); }         // of guests, who judge the running baking contest

    int32_t index_of(const Supplier& s) { return int32_t(&s - suppliers()); }
};
} // namespace pc2::sim
